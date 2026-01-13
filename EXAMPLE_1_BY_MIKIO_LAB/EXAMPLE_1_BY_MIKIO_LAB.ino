#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketServer.h>

// ===== Wi-Fi =====
const char* WIFI_SSID = "Wifi name";
const char* WIFI_PASS = "Password";

// ===== Motor Pins =====
#define ENA 23
#define IN1 22
#define IN2 21
#define ENB 19
#define IN3 18
#define IN4 5

// ===== RGB LED =====
#define RED 25
#define GREEN 26
#define BLUE 27

// ===== Ultrasonic =====
#define TRIG 14
#define ECHO 13

// ===== PWM Channels =====
#define CH_A 0
#define CH_B 1
#define CH_R 2
#define CH_G 3
#define CH_BB 4

int baseSpeed = 180;
bool automode = false;
unsigned long lastDistanceUpdate = 0;
long currentDistance = 0;

WebServer server(80);
WebSocketServer webSocket(81);

// ---------- Motor / RGB ----------
void setMotor(int L,int R){
  digitalWrite(IN3, L > 0);
  digitalWrite(IN4, L < 0);
  digitalWrite(IN1, R > 0);
  digitalWrite(IN2, R < 0);
  ledcWrite(CH_A, abs(R));
  ledcWrite(CH_B, abs(L));
}
void stopMotors() { setMotor(0, 0); }
void setRGB(int r, int g, int b) {
  ledcWrite(CH_R, r);
  ledcWrite(CH_G, g);
  ledcWrite(CH_BB, b);
}
// ---------- Ultrasonic ----------
long readDistanceCM() {
  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG, LOW);

  long duration = pulseIn(ECHO, HIGH, 30000); // 30 ms timeout
  if (duration == 0) return 999;              // no echo
  long dist = duration * 0.034 / 2;           // convert to cm
  return constrain(dist, 0, 400);
}

// ---------- Auto Avoid ----------
void autoModeBehavior() {
  currentDistance = readDistanceCM();

  // send live data to webpage
  if (millis() - lastDistanceUpdate > 500) {
    webSocket.broadcastTXT("{\"distance\":" + String(currentDistance) + "}");
    lastDistanceUpdate = millis();
  }

  Serial.print("Distance: ");
  Serial.print(currentDistance);
  Serial.println(" cm");

  if (currentDistance < 25) {
    setRGB(255, 0, 0);
    stopMotors();
    Serial.println("🚫 Obstacle detected — avoiding...");
    setMotor(-baseSpeed, -baseSpeed);  // back up
    delay(500);
    if (random(0, 2)) {                 // random turn
      Serial.println("↩️ Turning Left...");
      setMotor(-baseSpeed, baseSpeed);
    } else {
      Serial.println("↪️ Turning Right...");
      setMotor(baseSpeed, -baseSpeed);
    }
    delay(600);
  } else if (currentDistance < 50) {
    setRGB(255, 120, 0);
    Serial.println("⚠️ Object ahead — slowing down");
    setMotor(baseSpeed / 2, baseSpeed / 2);
  } else {
    setRGB(0, 255, 0);
    setMotor(baseSpeed, baseSpeed);
  }
}

// ---------- HTML Dashboard ----------
const char page[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 Smart Robot Dashboard</title>
<style>
body{background:radial-gradient(circle at top,#0d0f14,#050608);
color:#fff;font-family:'Segoe UI',Arial;margin:0;text-align:center;}
.card{background:rgba(255,255,255,0.05);border-radius:25px;
padding:20px;margin:15px auto;width:90%;max-width:420px;
box-shadow:0 4px 30px rgba(255,51,102,0.25);backdrop-filter:blur(10px);}
button{background:linear-gradient(45deg,#ff3366,#ff6699);border:none;color:#fff;
font-size:16px;padding:10px 25px;border-radius:12px;cursor:pointer;transition:.3s;}
button:hover{transform:scale(1.05);}
#joy{width:200px;height:200px;border-radius:50%;background:#222;margin:15px auto;
position:relative;touch-action:none;box-shadow:inset 0 0 15px rgba(255,255,255,.1);}
#stick{width:90px;height:90px;border-radius:50%;
background:linear-gradient(145deg,#ff3366,#ff6699);
position:absolute;top:60px;left:60px;transition:transform .05s;}
.slider{width:80%;accent-color:#ff3366;}
.statusBoard{margin-top:15px;text-align:left;background:rgba(255,255,255,.05);
border-radius:15px;padding:10px 15px;font-size:14px;}
#radarBar{height:12px;border-radius:10px;
background:linear-gradient(90deg,#00ff99,#ffcc00,#ff3366);
transition:width .3s,background .3s;}
footer{font-size:12px;color:#888;margin:15px;}
</style></head><body>
<h2>🤖 ESP32 Smart Robot Dashboard</h2>
<div class="card">
<b id="mode">Mode: MANUAL</b><br>
<button id="modeBtn">Switch to AUTO</button>
<div id="joy"><div id="stick"></div></div>
<p>Speed: <span id="speedVal">180</span></p>
<input type="range" id="speedSlider" class="slider" min="0" max="255" value="180"><br>
<label>LED:</label><input type="color" id="rgbPicker" value="#ff3366"><br><br>
<div class="statusBoard" id="statusBoard">
🧭 <b>Status:</b> Ready<br>
⚡ <b>Speed:</b> <span id="spdTxt">180</span><br>
🌈 <b>Color:</b> <span id="clrTxt">#ff3366</span><br>
📏 <b>Distance:</b> <span id="distVal">--</span> cm
<div id="radarBar" style="width:0%"></div>
🤖 <b>Auto:</b> <span id="autoTxt">OFF</span><br>
</div></div>
<footer>Made by Mikio Lab 🛠️</footer>
<script>
let ws=new WebSocket(`ws://${location.hostname}:81/`);
let j=document.getElementById('joy'),s=document.getElementById('stick');
let spd=document.getElementById('speedSlider'),spdVal=document.getElementById('speedVal');
let rgb=document.getElementById('rgbPicker'),btn=document.getElementById('modeBtn'),
mode=document.getElementById('mode'),autoTxt=document.getElementById('autoTxt'),
dist=document.getElementById('distVal'),radar=document.getElementById('radarBar'),
clrTxt=document.getElementById('clrTxt'),spdTxt=document.getElementById('spdTxt');
let active=false,auto=false,currentSpeed=parseInt(spd.value);

spd.oninput=()=>{currentSpeed=parseInt(spd.value);
spdVal.innerText=currentSpeed;spdTxt.innerText=currentSpeed;}
rgb.oninput=()=>{let c=rgb.value;clrTxt.innerText=c;
let r=parseInt(c.substr(1,2),16),g=parseInt(c.substr(3,2),16),
b=parseInt(c.substr(5,2),16);ws.send(JSON.stringify({rgb:[r,g,b]}));}
btn.onclick=()=>{auto=!auto;mode.innerText=auto?"Mode: AUTO":"Mode: MANUAL";
btn.innerText=auto?"Switch to MANUAL":"Switch to AUTO";
autoTxt.innerText=auto?"ON":"OFF";ws.send(JSON.stringify({auto:auto}));}
j.addEventListener('touchstart',e=>{active=true;e.preventDefault();});
j.addEventListener('touchend',e=>{active=false;
s.style.transform='translate(0,0)';ws.send(JSON.stringify({x:0,y:0,speed:0}));});
j.addEventListener('touchmove',e=>{
if(!active||auto)return;e.preventDefault();
let r=j.getBoundingClientRect();
let x=e.touches[0].clientX-r.left-100,y=e.touches[0].clientY-r.top-100;
let d=Math.sqrt(x*x+y*y);if(d>80){x=x/d*80;y=y/d*80;}
s.style.transform=`translate(${x}px,${y}px)`;
ws.send(JSON.stringify({x:x/80,y:y/80,speed:currentSpeed}));});
ws.onmessage=(e)=>{
let data=JSON.parse(e.data);
if(data.distance!==undefined){
let d=data.distance;dist.innerText=d;
let pct=Math.min(d/50*100,100); // scale 0–50 cm
radar.style.width=pct+"%";
if(d<25)radar.style.background="linear-gradient(90deg,#ff0000,#ff3366)";
else if(d<50)radar.style.background="linear-gradient(90deg,#ffcc00,#ffaa00)";
else radar.style.background="linear-gradient(90deg,#00ff99,#00ffcc)";
}};</script></body></html>
)rawliteral";

// ---------- WebSocket ----------
void onWebSocketEvent(uint8_t num,WStype_t type,uint8_t *payload,size_t len){
switch(type){
case WStype_DISCONNECTED: stopMotors(); break;
case WStype_TEXT:{
String msg((char*)payload);
msg.replace("{",""); msg.replace("}",""); msg.replace("\"","");
if(msg.indexOf("auto:")>=0){
autoMode = msg.indexOf("true")>=0;stopMotors();
Serial.println(autoMode?"AUTO ON":"AUTO OFF");return;}
if(msg.indexOf("rgb:")>=0){
int r=msg.substring(msg.indexOf("[")+1,msg.indexOf(",")).toInt();
int g=msg.substring(msg.indexOf(",")+1,msg.lastIndexOf(",")).toInt();
int b=msg.substring(msg.lastIndexOf(",")+1,msg.indexOf("]")).toInt();
setRGB(r,g,b);return;}
float x=0,y=0;int s=baseSpeed;
if(msg.indexOf("x:")>=0)x=msg.substring(msg.indexOf("x:")+2,
msg.indexOf(",",msg.indexOf("x:"))).toFloat();
if(msg.indexOf("y:")>=0)y=msg.substring(msg.indexOf("y:")+2,
msg.indexOf(",",msg.indexOf("y:"))).toFloat();
if(msg.indexOf("speed:")>=0)s=msg.substring(msg.indexOf("speed:")+6).toInt();
int L=(int)(s*y - s*x*0.5),R=(int)(s*y + s*x*0.5);
L=constrain(L,-255,255);R=constrain(R,-255,255);
if(!autoMode)setMotor(L,R);}break;
default:break;}}

void setup() {
  // put your setup code here, to run once:
  Serial.begin(115200);
  pinMode(IN1,OUTPUT);pinMode(IN2,OUTPUT);
  pinMode(IN3,OUTPUT);pinMode(IN4,OUTPUT);
  pinMode(TRIG,OUTPUT);pinMode(ECHO,INPUT);
  ledcSetup(CH_A,20000,8);ledcAttachPin(ENA,CH_A);
  ledcSetup(CH_B,20000,8);ledcAttachPin(ENB,CH_B);
  ledcSetup(CH_R,5000,8);ledcAttachPin(RED,CH_R);
  ledcSetup(CH_G,5000,8);ledcAttachPin(GREEN,CH_G);
  ledcSetup(CH_BB,5000,8);ledcAttachPin(BLUE,CH_BB);
  stopMotors();setRGB(255,0,255);
  randomSeed(analogRead(0));

  WiFi.begin(WIFI_SSID,WIFI_PASS);
  Serial.print("Connecting to ");Serial.println(WIFI_SSID);
  while(WiFi.status()!=WL_CONNECTED){delay(500);Serial.print(".");}
  Serial.println("\nConnected! IP: ");Serial.println(WiFi.localIP());

  server.on("/",[]{server.send_P(200,"text/html",page);});
  server.begin();webSocket.begin();webSocket.onEvent(onWebSocketEvent);
  Serial.println("Web + WebSocket server started!");
}

void loop() {
  server.handleClient();
  webSocket.loop();
  if(autoMode)autoModeBehavior();
}
