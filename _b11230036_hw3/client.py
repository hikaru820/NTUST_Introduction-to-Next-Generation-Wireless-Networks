import socket
import threading
import sys
from datetime import datetime

def get_timestamp():
    return datetime.now().strftime("[%H:%M]")

def receive_messages(client_socket):
    while True:
        try:
            message = client_socket.recv(1024).decode('utf-8')
            if message:
                print(f"{get_timestamp()}{message}")
                sys.stdout.flush()
            else:
                break
        except:
            break

def start_client(host="127.0.0.1", port=1234):
    client_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    
    try:
        client_socket.connect((host, port))
        print("Connected to the server.")

        first_message = client_socket.recv(1024).decode('utf-8')

        if first_message.startswith("REJECTED:"):
            error_msg = first_message.split(":", 1)[1]
            print(f"Unable to connect to server: {error_msg}.")
            client_socket.close()
            return
        
        # registration stage
        registered = False
        current_prompt = first_message

        while not registered:
            if "username" in current_prompt.lower() or "name" in current_prompt.lower():
                print(current_prompt)
                username = input(">> ")
                client_socket.send(username.encode('utf-8'))

                # recv response from server
                response = client_socket.recv(1024).decode('utf-8')

                if "has joined the chat" in response:
                    print(response)
                    registered = True
                else:
                    current_prompt = response
            else:
                print(f"Error: Unexpected message from server: {current_prompt}")
                client_socket.close()
                return

        receive_thread = threading.Thread(target=receive_messages, args=(client_socket,))
        receive_thread.daemon = True
        receive_thread.start()

        # main thread handle msg
        while True:
            message = input()

            if message.lower() == 'exit':
                print("You left the chat. Disconnected from server.")
                break

            if message.strip():
                sys.stdout.write('\033[A\r\033[K')
                sys.stdout.flush()
                client_socket.send(message.encode('utf-8'))
    
    except ConnectionRefusedError:
        print("Unable to connect to the server. Please check if the server is running.")
    except Exception as e:
        print(f"Error: {e}")
    finally:
        client_socket.close()


if __name__ == "__main__":
    start_client()