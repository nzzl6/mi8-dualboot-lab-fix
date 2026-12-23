#include <assert.h>
#include "../source/fixes/compass/heading-filter.h"
int main(void){
 M8HeadingFilter f={0};
 assert(m8_filter_heading(&f,359,0)==359);
 assert(m8_filter_heading(&f,0,0.05)==359);
 double a=m8_filter_heading(&f,10,0.1);
 assert(a>0 && a<10);
 double b=m8_filter_heading(&f,180,0.15);
 assert(b>a && b-a<=15.000001);
 assert(m8_filter_heading(&f,90,0)==90);
 for(int i=1;i<500;i++){a=m8_filter_heading(&f,i%360,i*0.05);assert(isfinite(a)&&a>=0&&a<360);}
 return 0;
}
