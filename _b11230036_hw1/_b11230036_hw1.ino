int ldrPins[3] = {A0, A1, A2};  // 光敏電阻
int ledPins[3] = {9, 10, 11};   // LED
int mode = 1;   // default mode

void setup() {
  // put your setup code here, to run once:
  Serial.begin(9600);
  for (int i = 0; i< 3; i++) {
    pinMode(ledPins[i], OUTPUT);
  }
}

void loop() {
  // put your main code here, to run repeatedly:
  if (Serial.available()) {
    mode = Serial.parseInt();
  }

  switch(mode) {
    case 1:
      modeOne();
      break;
    
    case 2:
      modeTwo();
      break;

    case 3:
      modeThree();
      break;
  }
}

void modeOne() {
  int light = analogRead(ldrPins[0]);
  Serial.println(light);

  int brightness = 0;
  if (light < 500)
    brightness = 255;
  else if (light < 700)
    brightness = 170;
  else if (light < 950)
    brightness = 85;
  else
    brightness = 0;

  for (int i = 0; i < 3; i++) {
    analogWrite(ledPins[i], brightness);
  }
}

void modeTwo() {
  int light = analogRead(ldrPins[0]);
  Serial.println(light);

  int brightness = map(light, 0, 1023, 255, 0);
  for (int i = 0; i < 3; i++) {
    analogWrite(ledPins[i], brightness);
  }
}

void modeThree() {
  int lights[3];
  int activeCount = 0;

  for (int i = 0; i< 3; i++) {
    lights[i] = analogRead(ldrPins[i]);
    if (lights[i] < 500)
      activeCount++;
  }

  int brightness = 0;
  if (activeCount == 1)
    brightness = 255;
  else if (activeCount == 2)
    brightness = 150;
  else if (activeCount == 3)
    brightness = 50;

  for (int i = 0; i < 3; i++) {
    if (lights[i] < 500)
      analogWrite(ledPins[i], brightness);
    else
      analogWrite(ledPins[i], 0);
  }
}
