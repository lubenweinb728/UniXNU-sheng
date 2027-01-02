#include <ApplicationServices/ApplicationServices.h>
#include <unistd.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/sysctl.h>
#include <time.h>
static void sample(void){
 char raw[65536]={0};size_t sz=sizeof(raw)-1;
 if(sysctlbyname("kern.unixnu_disp_diag",raw,&sz,0,0))exit(2);
 for(char *s=strtok(raw,"\n");s;s=strtok(NULL,"\n"))if(strstr(s,"swap stats")||strstr(s,"dpu9 motion")||strstr(s,"direct scanout")||strstr(s,"dpu9 ubwc"))puts(s);
}
static double now(void){return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)*1e-9;}
static int moves, synthetic;
static CGEventRef count(CGEventTapProxy p,CGEventType t,CGEventRef e,void*u){
 if(t==kCGEventMouseMoved){moves++;if(CGEventGetIntegerValueField(e,kCGEventSourceUserData)==0x5368656e674d76)synthetic++;}return e;
}
static void waitTo(double end){
 double dt;
 while((dt=end-now())>0)CFRunLoopRunInMode(kCFRunLoopDefaultMode,dt,false);
}
int main(int ac,char**av){
 CGRect r=CGDisplayBounds(CGMainDisplayID());
 CGEventRef old=CGEventCreate(NULL);CGPoint o=CGEventGetLocation(old);CFRelease(old);
 CFMachPortRef tap=CGEventTapCreate(kCGAnnotatedSessionEventTap,kCGTailAppendEventTap,kCGEventTapOptionListenOnly,CGEventMaskBit(kCGEventMouseMoved),count,NULL);
 if(!tap)return 4;
 CFRunLoopSourceRef src=CFMachPortCreateRunLoopSource(NULL,tap,0);
 CFRunLoopAddSource(CFRunLoopGetCurrent(),src,kCFRunLoopDefaultMode);
 int hz=ac>1?atoi(av[1]):120,sec=ac>2?atoi(av[2]):5;
 if(hz<1||hz>240||sec<1||sec>10)return 2;
 CGPoint p=CGPointMake(CGRectGetMidX(r),CGRectGetMaxY(r)-30);
 CGEventSourceRef s=CGEventSourceCreate(kCGEventSourceStatePrivate);
 CGEventSourceSetLocalEventsSuppressionInterval(s,0);
 CGWarpMouseCursorPosition(p);waitTo(now()+.35);
 moves=synthetic=0;sample();double start=now();int sent=0;
 for(int i=0;i<hz*sec;i++){
  if(CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState,0))return 3;
  double x=CGRectGetMidX(r)+0.21*r.size.width*sin(i*5.0/hz);
  CGEventRef ev=CGEventCreateMouseEvent(s,kCGEventMouseMoved,CGPointMake(x,p.y),0);
  CGEventSetIntegerValueField(ev,kCGMouseEventDeltaX,lround(x-p.x));p.x=x;
  CGEventPost(kCGHIDEventTap,ev);CFRelease(ev);sent++;
  waitTo(start+(i+1.)/hz);
 }
 waitTo(now()+.065);sample();
 CGEventRef e=CGEventCreate(NULL);CGPoint result=CGEventGetLocation(e);
 printf("sent=%d delivered=%d replay=%d elapsed=%.2f end_distance=%.1f\n",sent,moves,synthetic,now()-start,hypot(result.x-p.x,result.y-p.y));
 CGWarpMouseCursorPosition(o);return 0;
}
