/*car_02_1:1.除紧急刹车按钮，删除其余按钮以空出更多接口  2.全面用蓝牙经行调控运行时间和方向（后期让蓝牙调速度？）  3.暂时保留旋钮调速
  car_02_2:1.加入超声波测距（HC-SR04) 2.在<15cm时蜂鸣器报警并且急停*/
/*-------接线整理--------
1.TB6612F：
  A为左轮 外侧为紫线AO1 接D7  里侧为蓝线AO2 接D6
  B为右轮 外侧为黄线BO2 接D9  里侧为棕线BO1 接D8
2.HC-05:
  SoftwareSerial  RX=D3绿线, TX=D4白线（HC-05: TXD→D3, RXD→D4）
3.速度调节旋钮：
  CSL→A0   CSR→A1
4.急停按钮：
  Buttons→D11
  ------------------------*/
/*左轮{前走：**1 = 0 2 = 1**  后走：**1 = 1 2 = 0**}
  右轮{前走：**1 = 0 2 = 1**  后走：**1 = 1 2 = 0**}*/

/*----------------代码思路整理--------------------------------
   1.用enum把运行方向作为状态机再用switch case 配合一个状态更新函数-------先做方向函数在做更新状态函数在做状态机
   2.要想能够控制时间则检查收到方向命令前是否收到时间命令（用bool来查看是否有收到时间命令），每次运行完方向命令还得把之前收集到的时间命令删除（可以直接把bool的那个变成false)
   --还得设置等待时间——比如等待1s只收到了时间信号就把前面收到的信号归零
     -1-if (c < '9' &&  c > '0')是收到时间信号--设置个“a = a * 10 + 收到的数字”这样可以储存两位数的运行时间
      
   3.得有个电机死区PWM<30
    */
  #include <SoftwareSerial.h>
const uint8_t AIN1 = 7;
const uint8_t AIN2 = 6;
const uint8_t BIN1 = 8;
const uint8_t BIN2 = 9;
const uint8_t PWMA = 5;
const uint8_t PWMB = 10;
//速度
int leftS = 0;int rightS = 0;
int DeadLine = 30;   //电机死区
//蓝牙
SoftwareSerial bt(3,4);
//按钮类
const uint8_t CSL = A0;
const uint8_t CSR = A1;//两个旋钮控制速度
const uint8_t Buttons = 11;//急停按钮

//HC-SR04 
const uint8_t trig04 = A2;    //拉高10us后发波3
const uint8_t echo04 = A3;    //发波时变成HIGH,收到波后变成低电平。
unsigned long lastTrig = 0;   //上一次对trig04输出高是什么时候：有测量周期（建议大于60ms)
unsigned long Trignow = 0 ;   //现在发出波的时间：这个是测试有没有对trig04输出高后echo04有没有正常变为高电平的（检测是不是硬件问题）
unsigned long echoStart = 0;  //echo变成高电平的时间:在变为低电平时直接读一次micros()-echoStart = 间隔时间(Interval)
unsigned long Interval = 0;   //单位是us
float distance = -1.0;         //测量的距离是多少（厘米公式：Interval/58)(要小于15cm时报警)
   // 写HC-SR04的状态
   enum SR_state{SR_WAIT60, SR_WAIT_HIGH, SR_WAIT_LOW };      //依次代表等待60ms状态，等待echo升高，等待echo降低。顺序为：信号等待→发波→等待变高（这里测硬件）→变高/等待变低（这里作为echoStart起始点）→变低/信号等待（这里算时间间隔）
   SR_state state04 = SR_WAIT60;
   //发波函数
   void fabo(){
    digitalWrite(trig04,LOW);   delayMicroseconds(2);   //先拉低2us 
    digitalWrite(trig04,HIGH);  delayMicroseconds(10);  //拉高10us就发波
    digitalWrite(trig04,LOW);
    Trignow = micros();
    state04 = SR_WAIT_HIGH;
    }
   //状态更新+距离计算
   void calD() {          //Calculating distance
   switch(state04){
    case SR_WAIT60:
     if(millis() - lastTrig >= 60){lastTrig = millis(); fabo(); } break;
    case SR_WAIT_HIGH:
     if (digitalRead(echo04) == HIGH){ state04 = SR_WAIT_LOW;  echoStart = micros();
     }else if (micros() - Trignow >= 5000){distance = -9.0;   state04 = SR_WAIT60;} 
     break;   //如果超过5ms都没有变高测返回数字-9.0，这是要检查硬件问题
    case SR_WAIT_LOW:
     if(digitalRead(echo04) == LOW){
      Interval = micros() - echoStart;
      distance = Interval / 58.0;
      state04 = SR_WAIT60;}
      else if (micros() - echoStart >= 30000){    //超过30000us既517cm则判定为距离过远
      distance = -1;                   //如果返回值为-1那么代表距离过远
      state04 = SR_WAIT60;}  break; 
              }
   } 

bool hasnumber = false;   //有没有收到时间
unsigned long DeadTime = 1000 ;  //参数保留时间
uint32_t Tnum = 0;           //收到的时间放在这 Time Numer
unsigned long lastSec = 0 ;   //上一个参数收到的时间
bool limitRun = false ; //判断是否要进行运行时间限制
unsigned long deadlineTime = 0 ;   //运行时间是多少(是闹钟，算运行到什么时候，再通过now - deadlineTime > 0来判断是否到达运行时间)
//-------串口监视函数-----
void say(const char* msg){      //ai补充的串口监视函数，指针有点没搞懂
   Serial.println(msg);
   bt.println(msg);}
unsigned long Lastprint = 0; //上一次输出的时间（主要是距离的显示）
//-----------------------

//写方向函数
void Forward(){
            digitalWrite(AIN1,LOW);digitalWrite(AIN2,HIGH);
            digitalWrite(BIN1,LOW);digitalWrite(BIN2,HIGH);}
void Backward(){
            digitalWrite(AIN2,LOW);digitalWrite(AIN1,HIGH);
            digitalWrite(BIN2,LOW);digitalWrite(BIN1,HIGH);}
void turnLeft(){
            digitalWrite(AIN1,HIGH);digitalWrite(AIN2,LOW);
            digitalWrite(BIN1,LOW);digitalWrite(BIN2,HIGH);}//左转左轮后右轮前
void turnRight(){
            digitalWrite(AIN1,LOW);digitalWrite(AIN2,HIGH);
            digitalWrite(BIN1,HIGH);digitalWrite(BIN2,LOW);}//右转左轮前右轮后
void Stop(){
            digitalWrite(AIN1,HIGH);digitalWrite(AIN2,HIGH);
            digitalWrite(BIN1,HIGH);digitalWrite(BIN2,HIGH);}

//----写电机状态
enum  CarState {STOP,FORWARD,BACKWARD,LEFT,RIGHT};
CarState current_state = STOP;

//---------运行函数---------
void run(){
  leftS = constrain(map(analogRead(CSL),0,1023,0,255),0,255);
  rightS = constrain(map(analogRead(CSR),0,1023,0,255),0,255);

  if(leftS < DeadLine ){leftS = 0;}  if (rightS < DeadLine){rightS = 0;}
  analogWrite(PWMA,leftS);analogWrite(PWMB,rightS);

  switch (current_state){
    case STOP:     Stop();     break;
    case FORWARD:  Forward();  break;
    case BACKWARD: Backward(); break;
    case LEFT:     turnLeft(); break;
    case RIGHT:    turnRight();break;
    default:  break;
  }
 }
 //------解析字符串，同时把车的状态更新
void analysis(char c) {
if (c == '\r' || c == '\n') return;       // 过滤换行
if (c >= '0' && c <= '9' ){
  hasnumber = true ; lastSec = millis();
  Tnum = Tnum * 10 + ( c - '0');
  if (Tnum > 99){Tnum = 99;}
  return;                                 //因为有return所以用while判断收到消息后一直转，一直运行到字符解析完成
    }                                     //这个return的作用是防止字符污染防止运行时间的命令串到运行方向上
switch(c){
  case 'F': case 'S': case 'B':case 'L':case 'R':     //为任意一个时运行接下来的代码
  command(c,hasnumber ? Tnum : 0);
  Tnum = 0 ; //处理完了就储存数字归零（就是发了F B S L R 方向命令后会直接把之前储存的数字清空，后面就不用再清空了）
  hasnumber = false;
   }
}
//------因为这个要写个return所以在写个函数避免下（状态更新）
void command(char c , uint32_t sec){   //sec是Tnum储存的数字（要换成秒数）（用uint32_t是为了和Tnum对齐用uint8_t也是可以的毕竟会先对Tnum进行最大数限制99---内存不够先改这）
  switch(c){
    case 'F':current_state = FORWARD ;  break;
    case 'B':current_state = BACKWARD ; break;
    case 'L':current_state = LEFT ;     break;
    case 'R':current_state = RIGHT ;    break;
    case 'S':current_state = STOP ;     break;
    default: return;
  }
  if (c == 'S'){limitRun = false;}
  else if (sec > 0){
    limitRun = true ;   //当储存的时间大于0时开启运行时间限制
    deadlineTime = millis() + sec*1000ul ;  } //这个ul是让millis作为无符号可以有负号****理解错了这一段是按32位五符号运算避免数字溢出
    else {                                 //当时间小于0，或者没有输入时间时（hasnumber = false ,sec = 0)一直跑
    limitRun = false;                    //这个时候就不用顶闹钟（deadlineTime)了
    }
    Serial.print(F("OK "));
  Serial.print(c);
  if (limitRun) { Serial.print(' '); Serial.print(sec); Serial.print('s'); }
  Serial.println();
  bt.print(F("OK ")); bt.print(c);
  if (limitRun) { bt.print(' '); bt.print(sec); bt.print('s'); }
  bt.println();                       //把他理解成什么样通过串口直接显示，如输入“2F”应该会时显示：  ok F 2s （电脑串口和手机蓝牙同时显示）
}
//蜂鸣器(高电平触发)
const uint8_t voice =12;
const float WARN_ON  = 15.0;
const float WARN_OFF = 18.0;  //小于15cm报警并停车中间2cm时缓冲区
bool alarmOn = false;

void Warning(float d) {
  if (d < 0) return;                       // 无效数据，什么都不改
  if (!alarmOn && d <= WARN_ON) {          // 进入报警
    alarmOn = true;
    digitalWrite(voice, HIGH);
    current_state = STOP;
    limitRun = false;
    hasnumber = false;
    Tnum = 0;
    Stop();
    say("!! 距离过近，急停");
  } else if (alarmOn && d > WARN_OFF) {    // 解除报警
    alarmOn = false;
    digitalWrite(voice, LOW);
    say("距离已恢复");
  }
}
void setup (){
  pinMode(PWMA, OUTPUT); pinMode(PWMB, OUTPUT);
  pinMode(AIN1, OUTPUT); pinMode(AIN2, OUTPUT);
  pinMode(BIN1, OUTPUT); pinMode(BIN2, OUTPUT);
  pinMode(Buttons, INPUT_PULLUP);
  pinMode(trig04,OUTPUT);pinMode(echo04,INPUT);
  pinMode(voice, OUTPUT);
  Serial.begin(115200);
  bt.begin(9600);
  Stop();          // 上电就刹住，防止意外启动
  Serial.println(F("car_02 ready"));
  bt.println("car_02 ready");
 

}
void loop(){
unsigned long   now = millis();
//---------安全第一把急停按钮设在前面，同时不只改状态，直接调用Stop（）刹停。
   if (digitalRead(Buttons) == LOW) {
   current_state = STOP;
   limitRun = false;
   hasnumber = false;
   Tnum = 0;
   alarmOn = false;                 // 相当于复位键，防止蜂鸣器线送了之后一直叫。
   digitalWrite(voice, LOW);
   Stop();
}
//------看距离以及是否要警报和急停
   calD(); Warning(distance);
   if (millis() - Lastprint >= 200) {   //每0.2s汇报下现在的距离   
    Lastprint = millis();
    if (distance == -9.0)     {Serial.println(F("模块无响应")); bt.println(F("模块无响应"));}
    else if (distance == -1.0){Serial.println(F("距离过远")); bt.println(F("距离过远"));}
    else                      {Serial.println(distance); bt.println(distance);}
  }
//------看下运行时间到没到
  if (limitRun && (long)(now - deadlineTime) >= 0 ){    //时间到了状态切到STOP，把闹钟开关关了（limitRun）
    current_state = STOP;
    limitRun = false;
    say("时间结束");
  }
//-------超时未收到方向指令则直接清零
  if (hasnumber && (now - lastSec >= DeadTime) ){    //这里不用long不用符号
    hasnumber = false;
    Tnum = 0;
    say("参数清空");
  }
//---------蓝牙发送信号
  while(bt.available()){analysis(bt.read());}
//---------电脑连接发送信号
  while(Serial.available()){analysis(Serial.read());}
// 报警期间：只允许后退自救，其他一律停
  if (alarmOn && current_state != BACKWARD) {
    current_state = STOP;
  }
  run();


}