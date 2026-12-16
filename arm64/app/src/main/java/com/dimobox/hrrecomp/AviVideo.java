package com.dimobox.hrrecomp;

import android.media.MediaCodec;
import android.media.MediaFormat;
import android.os.SystemClock;
import android.util.Log;
import android.view.Surface;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Plays AVI/AVC clips whose 00dc chunks contain Annex B access units. */
final class AviVideo {
    private static final String TAG = "HRIntro";

    private AviVideo() {}
    static void play(ByteBuffer data,Surface surface,String index,java.io.File bank,java.util.function.BooleanSupplier stopped) throws Exception {
        ByteBuffer avi=data.order(ByteOrder.LITTLE_ENDIAN);
        int p=0;
        while(p+4<data.limit() && avi.getInt(p)!=0x69766f6d)p++;
        p+=4;
        MediaCodec codec=MediaCodec.createDecoderByType("video/avc");
        try (ClipSound audio=new ClipSound(bank,index,stopped)) {
            MediaFormat format=MediaFormat.createVideoFormat("video/avc",1280,720);
            format.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE,524288);
            codec.configure(format,surface,null,0);
            codec.start();
            MediaCodec.BufferInfo info=new MediaCodec.BufferInfo();
            int sent=0,shown=0;
            boolean eos=false;
            long start=0,last=SystemClock.elapsedRealtime();
            while(!stopped.getAsBoolean()){
                if(SystemClock.elapsedRealtime()-last>3500)throw new IOException("Video timeout");
                int input=eos?-1:codec.dequeueInputBuffer(1500);
                if(input>=0){
                    if(p+8<=data.limit() && avi.getInt(p)==0x63643030){
                        int n=avi.getInt(p+4);
                        if(n<1 || n>data.limit()-p-8)throw new IOException("Invalid AVI access unit");
                        ByteBuffer chunk=avi.duplicate();
                        chunk.position(p+8);chunk.limit(p+8+n);
                        codec.getInputBuffer(input).put(chunk);
                        codec.queueInputBuffer(input,0,n,40000L*sent++,0);
                        p+=8+n+(n&1);
                    }else{
                        codec.queueInputBuffer(input,0,0,40000L*sent,MediaCodec.BUFFER_FLAG_END_OF_STREAM);
                        eos=true;
                    }
                }
                int output=codec.dequeueOutputBuffer(info,3000);
                if(output>=0){
                    if(info.size>0){
                        if(shown==0){start=SystemClock.elapsedRealtime();audio.start(start);Log.i(TAG,"Playing clip "+index);}
                        long wait=start+40L*shown-SystemClock.elapsedRealtime();
                        if(wait>0)Thread.sleep(wait);
                        shown++;
                        last=SystemClock.elapsedRealtime();
                    }
                    codec.releaseOutputBuffer(output,info.size>0&&!stopped.getAsBoolean());
                    if((info.flags&MediaCodec.BUFFER_FLAG_END_OF_STREAM)!=0)break;
                }
            }
            Log.i(TAG,"Clip "+index+" frames "+shown);
        }finally{codec.release();}
    }
}
