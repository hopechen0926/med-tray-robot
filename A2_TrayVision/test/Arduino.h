// 極簡 Arduino 模擬層，只為了在電腦上跑 grafcet 邏輯
#pragma once
#include <string>
#include <unistd.h>  // ESP32 的 Arduino.h 也會帶進 link()、read() 等系統函式
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdint>
#include <deque>
#include <algorithm>
struct String {
  std::string s;
  String() {}
  String(const char* c):s(c){}
  String(const std::string& x):s(x){}
  String& operator+=(char c){s+=c;return *this;}
  String& operator+=(const char*c){s+=c;return *this;}
  String& operator+=(const String&o){s+=o.s;return *this;}
  String& operator+=(int v){s+=std::to_string(v);return *this;}
  void trim(){size_t a=s.find_first_not_of(" \t\r\n");size_t b=s.find_last_not_of(" \t\r\n");s=(a==std::string::npos)?"":s.substr(a,b-a+1);}
  void toUpperCase(){for(auto&c:s)c=toupper(c);}
  unsigned length()const{return s.size();}
  char operator[](int i)const{return s[i];}
  const char* c_str()const{return s.c_str();}
  bool operator==(const char*c)const{return s==c;}
};
inline String operator+(const char*a,const String&b){return String(std::string(a)+b.s);}
struct Stream {
  std::deque<char> in; std::string name;
  int available(){return in.size();}
  int read(){char c=in.front();in.pop_front();return c;}
  void println(const String&x){::printf("%s\n",x.c_str());}
  void println(const char*x){::printf("%s\n",x);}
  void printf(const char*f,...){va_list a;va_start(a,f);vprintf(f,a);va_end(a);}
  void begin(int){}
  void feed(const char*c){while(*c)in.push_back(*c++);}
};
static Stream Serial{{},"USB"};
static unsigned long fakeUs=0;
inline unsigned long micros(){return fakeUs+=1000;}
inline void delay(int){}
inline void pinMode(int,int){}
inline void digitalWrite(int,int){}
#define HIGH 1
#define LOW 0
#define OUTPUT 1
