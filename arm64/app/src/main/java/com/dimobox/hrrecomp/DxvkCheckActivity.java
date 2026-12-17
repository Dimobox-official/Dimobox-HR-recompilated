package com.dimobox.hrrecomp;

import android.content.SharedPreferences;
import android.os.Bundle;
import android.os.Process;
import android.os.SystemClock;
import android.view.*;
import android.widget.Toast;
import org.libsdl.app.SDLActivity;
import java.io.File;
import java.nio.file.Files;
import java.nio.charset.StandardCharsets;
import static com.dimobox.hrrecomp.MenuInput.*;

public final class DxvkCheckActivity extends SDLActivity {
    static final String SHOW_STARTUP_VIDEO = "com.dimobox.hrrecomp.SHOW_STARTUP_VIDEO";
    private static final String STARTUP_VIDEO_FINISHED = "startupVideoFinished";
    private StartupVideo startupVideo;
    private TouchPad pad;
    private GamepadInput controller;
    private ControllerHints hints;
    private PadLegend legend;
    private boolean autoHide, padInUse;
    private int activeDevice=-1;

    private void controllerUsed(int device) {
        if (activeDevice==device) {
            if (device<0) hints.destroy();
            return;
        }
        activeDevice=device;
        padInUse=device>=0;
        if (padInUse) {
            if (autoHide) pad.reset();
            pad.removeCallbacks(menuClick);
            menuCursor.clearPointer();
        }
        hints.active(device);
        updateControls();
    }

    private void setupGamepad(SharedPreferences prefs) {
        autoHide=prefs.getBoolean("hideTouchForPad",true);
        legend=new PadLegend(panel);
        hints=new ControllerHints(prefs);
        Gamepad state=new Gamepad(new Gamepad.Sink(){
            public void input(int code,int x,int y){DxvkCheckActivity.input(code,x,y);}
            public void navigate(int key){navigationKey(key);}
            public void pause(){press(ESCAPE);}
            public void skip(){if(startupVideo!=null)finishStartupVideo();else continueLevel();}
            public boolean report(int mask,float x,float y,float rx,float ry,float lt,float rt){
                return hints.report(controller.device(),mask,x,y,rx,ry,lt,rt);
            }
        },Integer.parseInt(prefs.getString("padSens","100"))/100f,prefs.getBoolean("padLamp",true));
        controller=new GamepadInput(pad,state,this::controllerUsed,prefs.getBoolean("controller",true));
        controller.scan();
    }

    private void controllerMode() {
        if (controller==null) return;
        controller.mode(!resumed || !hasWindowFocus() ? Gamepad.OFF :
                startupVideo!=null || movie!=null || LevelSkip.loading(sceneState) ? Gamepad.VIDEO :
                playing(sceneState) ? Gamepad.GAME : menu(sceneState) ? Gamepad.MENU : Gamepad.OFF);
    }
    private android.widget.RelativeLayout panel;
    private boolean separatePanel;
    private final int[] panelOrigin=new int[2];
    // This non-focusable application subwindow is attached to our own Activity.
    // It never captures input or requires permission to draw over other apps.
    private void attachControls() {
        if (isFinishing() || isDestroyed() || panel.getParent()!=null) return;
        WindowManager.LayoutParams lp = new WindowManager.LayoutParams(-1,-1,
            WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
            | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS
            | WindowManager.LayoutParams.FLAG_FULLSCREEN,
            android.graphics.PixelFormat.TRANSLUCENT);
        lp.token=getWindow().getDecorView().getWindowToken();
        lp.gravity=Gravity.TOP|Gravity.START;
        lp.setTitle(getPackageName()+".Controls");
        if(android.os.Build.VERSION.SDK_INT>=28)
            lp.layoutInDisplayCutoutMode=WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        try {
            getWindowManager().addView(panel,lp);
            separatePanel=true;
        } catch (WindowManager.BadTokenException | IllegalArgumentException failed) {
            android.util.Log.w("HRControls","Using inline controls",failed);
            if(panel.getParent()==null) mLayout.addView(panel,new ViewGroup.LayoutParams(-1,-1));
        }
        fitSurface();
    }
    private MenuCursor menuCursor;
    private MenuInput pointer;
    private MenuKeys menuKeys;
    private android.widget.TextView lightingButton;
    private int lighting;
    private int targetFps=60;
    private String fixedScene;
    private int bufferW,bufferH;
    private static native void setLighting(int mode);
    private static native void suspendSurface(boolean suspended);
    private final SurfaceHolder.Callback surfaceGate=new SurfaceHolder.Callback() {
        public void surfaceCreated(SurfaceHolder holder) {}
        public void surfaceChanged(SurfaceHolder holder,int format,int width,int height) {
            if (resumed && width>0 && height>0) {
                GameRefresh.request(DxvkCheckActivity.this,holder.getSurface(),targetFps);
                suspendSurface(false);
            }
        }
        public void surfaceDestroyed(SurfaceHolder holder) { suspendSurface(true); }
    };
    private void updateLighting() {
        setLighting(lighting);
        lightingButton.setText("Свет  ·  "+Launcher.LIGHT_OPTIONS[lighting]);
    }
    private void attachLighting(SharedPreferences prefs) {
        lighting=GameRefresh.smooth(prefs)?2:java.util.Arrays.asList("0","1","2").indexOf(prefs.getString("lighting","2"));
        if(lighting<0)lighting=2;
        lightingButton=new android.widget.TextView(this);
        lightingButton.setTextColor(Launcher.CYAN);
        lightingButton.setBackgroundColor(0xe509111b);
        lightingButton.setTextSize(15);
        int dp=Math.max(1,Math.round(14*getResources().getDisplayMetrics().density));
        lightingButton.setPadding(dp,dp,dp,dp);
        lightingButton.setVisibility(View.GONE);
        lightingButton.setOnClickListener(v->{
            lighting=(lighting+1)%Launcher.LIGHT_OPTIONS.length;
            // A live adjustment lasts until the session ends. Only the launcher writes renderer preferences.
            updateLighting();
        });
        android.widget.RelativeLayout.LayoutParams lp=new android.widget.RelativeLayout.LayoutParams(-2,-2);
        lp.addRule(android.widget.RelativeLayout.ALIGN_PARENT_BOTTOM);
        lp.setMargins(dp,dp,dp,dp);
        panel.addView(lightingButton,lp);
        updateLighting();
    }
    private boolean captureMouse, mouseCaptureRequested;
    private boolean fillDisplay;
    private final LevelSkip skip = new LevelSkip();
    private boolean resumed;
    private Toast skipMessage;

    static void enterFullscreen(Window window) {
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        window.getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) enterFullscreen(getWindow());
        if (pad != null) {
            if (!focused) {
                skip.lostFocus();
                hideSkipMessage();
                resetInput();
            }
            updateControls();
        }
    }

    private void updateControls() {
        boolean game = playing(sceneState) && movie == null && startupVideo == null;
        controllerMode();
        boolean showPad=game && touchEnabled && !(padInUse && autoHide);
        if (showPad!=(pad.getVisibility()==View.VISIBLE)) {
            pad.setVisibility(showPad ? View.VISIBLE : View.INVISIBLE);
            if (showPad) pad.post(()->android.util.Log.i("HRControls","pad "+pad.getWidth()+"x"+
                    pad.getHeight()+" separate="+separatePanel+" shown="+pad.isShown()));
        }
        requestMouseCapture(captureMouse && game && hasWindowFocus());
        boolean interactive = movie == null && startupVideo == null && menu(sceneState);
        menuCursor.setVisibility(interactive ? View.VISIBLE : View.INVISIBLE);
        menuKeys.showForMenu(interactive && !(padInUse && autoHide));
        if(legend!=null) legend.show(interactive && padInUse && !pointer.expectsKey(sceneState) ? hints.family() : 0);
        lightingButton.setVisibility(interactive && (sceneState&LEVEL_READY)!=0 ? View.VISIBLE : View.GONE);
    }
    private void requestMouseCapture(boolean enabled) {
        if (mouseCaptureRequested == enabled) return;
        mouseCaptureRequested = enabled;
        setMouseCapture(enabled);
    }

    private LevelVideo movie;
    private boolean touchEnabled;
    private void closeMovie(){
        LevelVideo old=movie;
        movie=null;
        if(old!=null)old.stop();
    }
    private void hideSkipMessage() {
        if (skipMessage != null) { skipMessage.cancel(); skipMessage=null; }
    }
    private static native int scene();
    private static native void skipLoadingMovie();
    private static native String takeMovie();
    private int sceneState = -1, pulse;
    private final Runnable menuClick = () -> {
        int now = scene();
        if (hasWindowFocus() && startupVideo == null && movie == null
                && sameMenu(sceneState, now) && !pointer.expectsKey(now)) press(LEFT);
    };
    private final Runnable release=()->{if(pulse!=0)input(pulse,0,0);pulse=0;};
    private void resetInput() {
        if (controller!=null) controller.reset();
        pad.reset();
        pad.removeCallbacks(release);
        pad.removeCallbacks(menuClick);
        release.run();
        pointer.cancel();
        menuCursor.clearPointer();
    }
    private void press(int key){
        pad.removeCallbacks(menuClick);
        pad.removeCallbacks(release);
        release.run();
        pulse=key;
        input(key,1,0);
        pad.postDelayed(release,HOLD_MS);
    }
    private void navigationKey(int code) {
        int now = scene();
        if (movie != null || startupVideo != null || !hasWindowFocus() || !sameMenu(sceneState, now)) return;
        pointer.cancel();
        menuCursor.clearPointer();
        press(code);
    }
    private final Runnable refresh=new Runnable(){
        public void run(){
            if(pad==null || isFinishing() || isDestroyed())return;
            String path=takeMovie();
            int state=scene();
            if(path!=null){
                closeMovie();
                if(!skip.pending() && LevelClips.find(path)!=null){
                    movie=new LevelVideo(DxvkCheckActivity.this,mLayout,getIntent().getStringExtra(RuntimeCheckActivity.GAME_DIR),path);
                    movie.start();
                }
            }
            if (movie != null) {
                boolean returnedToMenu = (state & MAIN_MENU) != 0
                    && (state & LOADING) == 0;
                if (returnedToMenu || movie.finished()) {
                    // Closing a failed decoder or a destroyed surface isn't a
                    // request to press Enter. Natural playback completion is.
                    if (movie.completedNormally() && LevelSkip.loading(state)) skip.request(state);
                    closeMovie();
                }
            }
            if(state!=sceneState){
                if (!sameMenu(sceneState, state)) resetInput();
                sceneState=state;
                if (playing(state) && targetFps>=60 && resumed)
                    GameRefresh.request(DxvkCheckActivity.this,((SurfaceView)mSurface).getHolder().getSurface(),targetFps);
                android.util.Log.i("HRControls","scene="+state);
            }
            if (!LevelSkip.loading(state)) hideSkipMessage();
            boolean available=resumed && hasWindowFocus() && movie==null && startupVideo==null;
            if (skip.tick(state,SystemClock.uptimeMillis(),available) && scene()==state) {
                android.util.Log.i("HRControls", "Continuing level load, scene="+state);
                press(ENTER);
            }
            updateControls();
            pad.postDelayed(this,50);
        }
    };
    private void resumePointer() {
        if(!padInUse) return;
        controller.idle();
        hints.idle();
        activeDevice=-1;
        padInUse=false;
        updateControls();
    }
    @Override public boolean dispatchTouchEvent(MotionEvent e){
        if (padInUse && isTouch(e) && e.getActionMasked()==MotionEvent.ACTION_DOWN)
            resumePointer();
        if (startupVideo != null) {
            if (e.getActionMasked() == MotionEvent.ACTION_UP) finishStartupVideo();
            return true;
        }
        if (movie != null) {
            if (e.getActionMasked() == MotionEvent.ACTION_UP) continueLevel();
            return true;
        }
        if (pad != null && isTouch(e) && !playing(sceneState) && !menu(sceneState)) {
            if (e.getActionMasked() == MotionEvent.ACTION_UP && sceneState >= 0
                    && (sceneState & LOADING) != 0) continueLevel();
            return true;
        }
        // Keep SDL in charge of the physical mouse. Forward only touch events
        // to the transparent panel, preserving every pointer ID and timestamp.
        if (separatePanel && isTouch(e) && (menu(sceneState) || (playing(sceneState) && touchEnabled))) {
            MotionEvent local=MotionEvent.obtain(e);
            try {
                panel.getLocationOnScreen(panelOrigin);
                local.offsetLocation(e.getRawX()-e.getX()-panelOrigin[0], e.getRawY()-e.getY()-panelOrigin[1]);
                if (panel.dispatchTouchEvent(local)) return true;
            } finally { local.recycle(); }
        }
        return super.dispatchTouchEvent(e);
    }

    private static boolean isTouch(MotionEvent e) {
        return e.isFromSource(InputDevice.SOURCE_TOUCHSCREEN) || e.isFromSource(InputDevice.SOURCE_STYLUS);
    }

    private boolean menuTouch(View view, MotionEvent e) {
        if (!isTouch(e)) return false; // physical mouse goes to SDL
        int action = e.getActionMasked();
        int w = view.getWidth(), h = view.getHeight();
        MenuInput.Action result;
        if (action == MotionEvent.ACTION_DOWN) {
            pad.removeCallbacks(menuClick);
            if (pulse == LEFT) release.run();
            result = pointer.begin(sceneState, e.getPointerId(0), e.getX(), e.getY(), w, h);
        } else if (action == MotionEvent.ACTION_MOVE || action == MotionEvent.ACTION_UP) {
            int i = e.findPointerIndex(pointer.finger());
            if (i < 0) { pointer.cancel(); return true; }
            result = pointer.update(sceneState, e.getPointerId(i), e.getX(i), e.getY(i), w, h,
                action == MotionEvent.ACTION_UP);
        } else {
            if (action == MotionEvent.ACTION_CANCEL || action == MotionEvent.ACTION_POINTER_DOWN)
                pointer.cancel();
            return true;
        }
        if (result == MenuInput.Action.CONTINUE) {
            navigationKey(ENTER);
        } else if (result == MenuInput.Action.MOVE || result == MenuInput.Action.CLICK) {
            if (!sameMenu(sceneState, scene())) { pointer.cancel(); return true; }
            int x = pointer.x(), y = pointer.y();
            menuCursor.pointAt(x, y, pointer.relative());
            input(WARP, x, y);
            if (result == MenuInput.Action.CLICK) {
                // Give Scaleform time to update hover before a single mouse-down.
                android.util.Log.i("HRControls","menu "+x+","+y+" on "+w+"x"+h);
                pad.postDelayed(menuClick, HOVER_MS);
            }
        }
        return true;
    }

    private void continueLevel() {
        if (!resumed || !hasWindowFocus()) return;
        int state = scene();
        boolean hadMovie=movie!=null;
        if (hadMovie) closeMovie();
        if (LevelSkip.loading(state)) {
            skip.request(state);
            skipLoadingMovie();
            if (hadMovie) {
                hideSkipMessage();
                skipMessage=Toast.makeText(this,"Ролик пропущен. Загружается уровень…",Toast.LENGTH_SHORT);
                skipMessage.show();
            }
            android.util.Log.i("HRControls","Queued level continuation, scene="+state);
        }
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e){
        controllerMode();
        if (controller!=null && controller.motion(e)) return true;
        if (padInUse && e.isFromSource(InputDevice.SOURCE_MOUSE)) resumePointer();
        return super.dispatchGenericMotionEvent(e);
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e){
        controllerMode();
        if (controller!=null && controller.key(e)) return true;
        if (padInUse && e.getAction()==KeyEvent.ACTION_DOWN && !e.isSystem()
                && e.isFromSource(InputDevice.SOURCE_KEYBOARD)) resumePointer();
        if (startupVideo != null) {
            int key = e.getKeyCode();
            if (key == KeyEvent.KEYCODE_VOLUME_UP || key == KeyEvent.KEYCODE_VOLUME_DOWN
                    || key == KeyEvent.KEYCODE_VOLUME_MUTE) return super.dispatchKeyEvent(e);
            if (e.getAction() == KeyEvent.ACTION_UP && !e.isCanceled()) finishStartupVideo();
            return true;
        }
        if(pad!=null && e.getKeyCode()==KeyEvent.KEYCODE_BACK){
            if(e.getAction()==KeyEvent.ACTION_DOWN && e.getRepeatCount()==0){
                if (movie != null || LevelSkip.loading(sceneState)) continueLevel();
                else press(ESCAPE);
            }
            return true;
        }
        if (pad != null && e.getAction() == KeyEvent.ACTION_DOWN && menu(sceneState)
                && !e.isSystem() && movie == null) {
            pad.removeCallbacks(menuClick);
            menuCursor.clearPointer();
        }
        return super.dispatchKeyEvent(e);
    }
    private static native void input(int code,int x,int y);
    private static native void setMouseCapture(boolean enabled);

    @Override protected String[] getLibraries() {
        return EngineLaunch.libraries();
    }

    // The viewport and touch overlay must share the same bounds.
    private void fitSurface() {
        if (mLayout==null || mSurface==null) return;
        int w=mLayout.getWidth(), h=mLayout.getHeight();
        if (w<=0 || h<=0) return;
        int vw = viewportWidth(w, h, fillDisplay);
        int vh = viewportHeight(w, h, fillDisplay);
        // Reduce the Vulkan presentation surface as well as the scene. The
        // overlay and gestures continue using physical display coordinates.
        if (fixedScene!=null) {
            EngineLaunch.Mode mode=EngineLaunch.mode(vw,vh,fixedScene);
            if (bufferW!=mode.width || bufferH!=mode.height) {
                bufferW=mode.width; bufferH=mode.height;
                ((SurfaceView)mSurface).getHolder().setFixedSize(bufferW,bufferH);
                android.util.Log.i("HRControls","smooth60 surface "+bufferW+"x"+bufferH+
                    " scene "+mode.sceneWidth()+"x"+mode.sceneHeight());
            }
        }
        for (View layer : new View[]{mSurface, pad, menuCursor}) {
            ViewGroup.LayoutParams current = layer.getLayoutParams();
            if (current != null && current.width == vw && current.height == vh) continue;
            android.widget.RelativeLayout.LayoutParams lp =
                new android.widget.RelativeLayout.LayoutParams(vw, vh);
            lp.addRule(android.widget.RelativeLayout.CENTER_IN_PARENT);
            layer.setLayoutParams(lp);
        }
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        enterFullscreen(getWindow());
        if (mLayout!=null && getIntent().hasExtra(RuntimeCheckActivity.GAME_DIR)) {
            mLayout.setBackgroundColor(0xff000000);
            SharedPreferences settings = getSharedPreferences("renderer", 0);
            targetFps=GameRefresh.limit(this,settings);
            if(GameRefresh.smooth(settings))fixedScene=GameRefresh.height(settings);
            touchEnabled = settings.getBoolean("touch", true);
            captureMouse = settings.getBoolean("captureMouse", true);
            fillDisplay = settings.getBoolean("fillDisplay", true);
            pad=new TouchPad(this,DxvkCheckActivity::input);
            pad.setVisibility(View.INVISIBLE);
            panel=new android.widget.RelativeLayout(this);
            panel.setMotionEventSplittingEnabled(false);
            panel.addView(pad,new ViewGroup.LayoutParams(-1,-1));
            pointer = new MenuInput(settings.getBoolean("menuTouchpad", false),
                ViewConfiguration.get(this).getScaledTouchSlop());
            menuCursor = new MenuCursor(this, getIntent().getStringExtra(RuntimeCheckActivity.GAME_DIR));
            menuCursor.setVisibility(View.INVISIBLE);
            menuCursor.setOnTouchListener(this::menuTouch);
            panel.addView(menuCursor, new ViewGroup.LayoutParams(-1, -1));
            menuKeys = new MenuKeys(this, this::navigationKey);
            menuKeys.showForMenu(false);
            menuKeys.attach(panel);
            attachLighting(settings);
            setupGamepad(settings);
            ((SurfaceView)mSurface).getHolder().addCallback(surfaceGate);
            mLayout.post(this::attachControls);
            fitSurface();
            mLayout.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->fitSurface());
            boolean showStartupVideo = getIntent().getBooleanExtra(SHOW_STARTUP_VIDEO, false)
                && (state == null || !state.getBoolean(STARTUP_VIDEO_FINISHED));
            if (showStartupVideo) {
                getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                // SDL starts its render thread when this surface first becomes available.
                mSurface.setVisibility(View.INVISIBLE);
                startupVideo = new StartupVideo(this, getIntent().getStringExtra(RuntimeCheckActivity.GAME_DIR),
                    this::finishStartupVideo);
                mLayout.addView(startupVideo, new ViewGroup.LayoutParams(-1, -1));
                android.util.Log.i("HRIntro", "Startup clips in game activity");
            } else {
                pad.post(refresh);
            }
        }
    }

    private void finishStartupVideo() {
        if (startupVideo == null || isFinishing() || isDestroyed()) return;
        removeStartupVideo();
        mSurface.setVisibility(View.VISIBLE);
        pad.post(refresh);
        android.util.Log.i("HRIntro", "Startup clips finished, revealing game surface");
    }

    private void removeStartupVideo() {
        StartupVideo old = startupVideo;
        startupVideo = null;
        if (old != null) {
            old.cancel();
            mLayout.removeView(old);
        }
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        state.putBoolean(STARTUP_VIDEO_FINISHED, startupVideo == null);
        super.onSaveInstanceState(state);
    }

    @Override protected String[] getArguments() {
        String game = getIntent().getStringExtra(RuntimeCheckActivity.GAME_DIR);
        SharedPreferences p=getSharedPreferences("renderer",0);
        File root=getFilesDir();
        try {
            android.system.Os.setenv("HR_DISTORTION",p.getBoolean("mobileFx",true)?"1":"0",true);
            android.system.Os.setenv("HR_WINDOW_GAMMA",game==null?"100":p.getString("gamma","160"),true);
            android.system.Os.setenv("HR_FRAME_LIMIT",game==null?"0":Integer.toString(targetFps),true);
            boolean smooth=game!=null && GameRefresh.smooth(p);
            String conf="dxgi.maxFrameRate = 0\n"
                +"dxgi.syncInterval = "+(smooth?"0":p.getString("sync","-1"))+"\n"
                +"dxgi.maxFrameLatency = "+(smooth?"2":p.getString("latency","0"))+"\n"
                +"d3d11.samplerAnisotropy = "+(smooth?"2":p.getString("af","-1"))+"\n"
                +"d3d11.disableMsaa = "+(smooth || p.getBoolean("noaa",true)?"True":"False")+"\n"
                // Dynamically-indexed constant buffers (the skinning bone palette) become
                // SSBOs; the proprietary Adreno compiler miscompiles dynamic uniform-block
                // indexing and drops skinned meshes, while SSBO indexing works.
                +"d3d11.constantBufferRangeCheck = True\n";
            Files.write(new File(root,"dxvk.conf").toPath(),conf.getBytes(StandardCharsets.UTF_8));
            int sw=mSurface!=null?mSurface.getWidth():0,sh=mSurface!=null?mSurface.getHeight():0;
            if (sw<=0 || sh<=0) {
                android.graphics.Point size=new android.graphics.Point();
                getWindowManager().getDefaultDisplay().getRealSize(size);
                sw=size.x; sh=size.y;
            }
            boolean adapt=p.getBoolean("fillDisplay",true);
            int vw=viewportWidth(sw,sh,adapt), vh=viewportHeight(sw,sh,adapt);
            android.util.Log.i("HRControls","window "+sw+"x"+sh+" viewport "+vw+"x"+vh);
            for (java.util.Map.Entry<String,String> pair : EngineLaunch.environment(root,
                game==null?"":p.getString("hud","fps"),game==null?"":p.getString("args",""),
                smooth?GameRefresh.height(p):p.getString("height","720"),vw,vh).entrySet())
                android.system.Os.setenv(pair.getKey(),pair.getValue(),true);
            note("Системный Vulkan · " + EngineLaunch.VERSION);
        } catch(Exception error) {
            String message="Системный Vulkan · " + error.getMessage();
            note(message);
            runOnUiThread(()->Toast.makeText(this,message,Toast.LENGTH_LONG).show());
        }
        return EngineLaunch.arguments(game,root,getIntent().getBooleanExtra("probe",false));
    }

    private void note(String text) {
        try {
            Files.write(new File(getFilesDir(),"last-driver.txt").toPath(),text.getBytes(StandardCharsets.UTF_8));
        } catch(java.io.IOException ignored) {}
    }
    @Override protected void onResume() {
        super.onResume();
        resumed=true;
        if (pad!=null && ((SurfaceView)mSurface).getHolder().getSurface().isValid()) {
            GameRefresh.request(this,((SurfaceView)mSurface).getHolder().getSurface(),targetFps);
            suspendSurface(false);
        }
        ClipSound.setBackground(false);
    }
    @Override protected void onPause() {
        ClipSound.setBackground(true);
        resumed=false;
        if (pad!=null) suspendSurface(true);
        skip.lostFocus();
        hideSkipMessage();
        requestMouseCapture(false);
        if (pad != null) resetInput();
        super.onPause();
    }
    @Override protected void onDestroy() {
        if (controller!=null) {controller.destroy(); controller=null;}
        if (hints!=null) {hints.destroy(); hints=null;}
        skip.clear();
        hideSkipMessage();
        requestMouseCapture(false);
        if (pad != null) {
            ((SurfaceView)mSurface).getHolder().removeCallback(surfaceGate);
            pad.removeCallbacks(refresh); resetInput();
        }
        removeStartupVideo();
        closeMovie();
        if (separatePanel) {
            getWindowManager().removeViewImmediate(panel);
            separatePanel=false;
        }
        super.onDestroy();
        if (isFinishing()) Process.killProcess(Process.myPid());
    }
}
