#pragma once
#include <cmath>
// Millimetres from the trigger, +Y along the barrel. The two renderers
// consume the same geometry. Hands are a separate first-person layer.
template<class Emit>
static void sandboxToolShape(bool physics,bool hands,Emit emit){
    auto part=[&](float x,float y,float z,float w,float l,float h,int material,float angle=0.f){
        emit(x*.001f,y*.001f,z*.001f,w*.001f,l*.001f,h*.001f,material,angle);
    };
    if(hands){
        for(int side:{1,-1}){
            float s=float(side),y=side>0?0.f:physics?162.f:49.f;
            float x=side>0?0.f:physics?-45.f:-19.f;
            part(x+s*36,y-77,-110,73,170,75,2,s*.32f);
            // Sleeves taper from the wrist and continue beyond the lower frustum.
            for(int j=0;j<5;j++){
                float xx=x+s*(49+j*10),yy=y-138-j*41,zz=-129-j*24;
                part(xx,yy,zz,84+j*4,72,86+j*4,2,s*.4f);
                part(xx,yy-6,zz+24,79+j*4,44,55,0,s*.4f);
                part(xx+s*9,yy-7,zz+48,44,31,9,2,s*.4f);
            }
            for(int j=0;j<3;j++)
                part(x+s*41,y-58-j*28,-100-j*7,78,24,76,j==0?1:0,s*.32f);
            part(x+s*29,y-8,-74,46,87,85,2,s*.2f);
            part(x+s*48,y-13,-67,16,63,59,0,s*.14f);
            part(x+s*55,y-16,-61,5,39,7,3,s*.14f);
            for(int j=0;j<4;j++){
                float z=-44.f-j*18;
                part(x+s*22,y+23,z,24,43,17,2);
                part(x+s*27,y+30,z,19,21,14,0);
                part(x+s*3,y+42,z,45,19,16,2);
                part(x-s*16,y+34,z,16,24,15,2);
            }
            part(x-s*15,y-16,-41,24,61,23,2,s*.35f);
        }
        return;
    }
    part(0,0,-66,40,59,122,2);
    part(0,physics?60:34,0,84,physics?231:166,73,2);
    part(0,physics?53:30,23,78,physics?212:153,42,0);
    for(int s:{-1,1}){
        part(s*42,35,3,12,130,57,1);
        for(int j=0;j<6;j++)part(s*49,9+j*14,10,5,7,28,2);
        part(s*44,36,-20,11,101,5,3);
    }
    // Rear status display with an inset bezel.
    part(0,-54,8,77,14,54,0);
    for(int s:{-1,1}){
        part(s*37,-59,8,7,13,39,1);
        for(int k:{-1,1})part(s*32,-63,8+k*22,5,4,5,2);
    }
    part(0,-62,8,63,6,40,2);
    for(int j=0;j<5;j++)part(j*10-20,-66,5,6,3,9+j*4,3);
    if(!physics){
        part(0,134,3,58,50,53,0);
        part(0,161,3,47,9,38,3);
        part(0,175,3,42,21,35,2);
        part(0,36,49,22,93,12,1);
        part(-47,60,8,12,72,44,0);
        part(-55,60,8,6,56,28,2);
        for(int j=0;j<4;j++)part(-59,40+j*12,8,4,5,17,3);
        part(0,2,57,11,14,6,3);
        return;
    }
    part(-45,162,-70,38,52,111,2);
    part(-24,162,-30,82,52,32,0);
    part(0,227,0,65,161,65,3);
    for(int s:{-1,1}){
        part(s*54,28,43,17,132,27,2);
        part(s*55,27,57,14,113,6,3);
    }
    for(int i=0;i<6;i++)part(0,-21+i*20,50,73,12,11,0);
    for(int j=0;j<4;j++)for(int k=0;k<16;k++){
        float a=k*.392699082f,r=j==1?61.f:56.f;
        part(-sinf(a)*r,139+j*44,cosf(a)*r,24,22,14,j==1?1:0,a);
    }
    for(int k=0;k<3;k++){
        float a=1.04719755f+2.0943951f*k;
        auto rail=[&](float r,float y,float w,float l,float h,int color){
            part(-sinf(a)*r,y,cosf(a)*r,w,l,h,color,a);
        };
        rail(72,215,35,177,28,2);
        rail(84,230,25,132,11,1);
        rail(91,233,10,93,5,3);
        rail(79,330,31,96,23,0);
        rail(68,376,25,23,45,1);
        rail(47,380,19,16,17,3);
    }
}
