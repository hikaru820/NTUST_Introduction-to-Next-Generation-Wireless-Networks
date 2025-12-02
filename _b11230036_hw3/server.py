import socket
import threading
import sys
from datetime import datetime

clients = {}
usernames = set()
clients_lock = threading.RLock()
MAX_CLIENTS = 3

def get_timestamp():
    return datetime.now().strftime("[%H:%M]")

def broadcast(message, exclude_socket=None):
    # broadcast to all the clients
    with clients_lock:
        disconnected = []
        for client_socket in clients:
            if client_socket != exclude_socket:
                try:
                    client_socket.send(message.encode('utf-8'))
                except:
                    disconnected.append(client_socket)
        
        # delete disconnected client
        for client_socket in disconnected:
            remove_client(client_socket)

def remove_client(client_socket):
    # remove client
    with clients_lock:
        if client_socket in clients:
            username = clients[client_socket]
            del clients[client_socket]
            usernames.discard(username)
            
            # notify server and client
            leave_msg = f"{username} has left the chat."
            print(f"{get_timestamp()}{leave_msg}")
            broadcast(leave_msg)
    
    try:
        client_socket.close()
    except:
        pass

def handle_client(client_socket, addr):
    # handle one client
    username = None

    try:
        # username registration
        registered = False
        while not registered:
            try:
                if username is None:
                    client_socket.send("Enter your username:".encode('utf-8'))
                else:
                    client_socket.send("Name already in use. Please enter a different name.".encode('utf-8'))

                # receive username
                username = client_socket.recv(1024).decode('utf-8').strip()  

                if not username:
                    continue

                # check the username is already have
                with clients_lock:
                    if username in usernames:
                        continue
                    else:
                        usernames.add(username)
                        clients[client_socket] = username
                        registered = True
                        break
            
            except:
                client_socket.close()
                return
        
        if not registered:
            client_socket.close()
            return
        
        # notify successful msg
        join_msg = f"{username} has joined the chat."
        print(f"{get_timestamp()}{join_msg}")

        broadcast(join_msg, exclude_socket=client_socket)
        
        client_socket.send(join_msg.encode('utf-8'))

        # keep recv msg
        while True:
            try:
                message = client_socket.recv(1024).decode('utf-8').strip()
                
                if not message:
                    break
                
                if message.lower() == 'exit':
                    break
                
                # format msg
                formatted_msg = f"{username}: {message}"
                print(f"{get_timestamp()}{username} sent: {message}")
                
                # broadcast to client
                with clients_lock:
                    for client in clients:
                        try:
                            client.send(formatted_msg.encode('utf-8'))
                        except:
                            pass
                
            except:
                break
    
    except Exception as e:
        print(f"{get_timestamp()}Error handling client: {e}")
    
    finally:
        remove_client(client_socket)

def start_server(host="127.0.0.1", port=1234):
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind((host, port))
    server.listen(5)

    print(f"{get_timestamp()}Server started on {host}:{port}")

    while True:
        try:
            client_socket, addr = server.accept()

            # check # of clients
            with clients_lock:
                current_clients = len(clients)
            
            if current_clients >= MAX_CLIENTS:
                print(f"{get_timestamp()}Connection attempt from {addr} rejected: Maximum connections reached.")

                try:
                    # send rejection msg to clients
                    reject_msg = "REJECTED:Maximum connections reached"
                    client_socket.send(reject_msg.encode('utf-8'))
                    client_socket.close()

                except:
                    pass
            else:
                print(f"{get_timestamp()}New connection from {addr}")

                # create new thread for each client
                client_thread = threading.Thread(target=handle_client, args=(client_socket, addr))
                client_thread.daemon = True
                client_thread.start()
        
        except KeyboardInterrupt:
            print(f"\n{get_timestamp()}Server shutting down...")
            break
        except Exception as e:
            print(f"{get_timestamp()}Error accepting connection: {e}")
    
    server.close()


if __name__ == "__main__":
    start_server()