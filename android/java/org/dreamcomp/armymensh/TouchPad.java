package org.dreamcomp.armymensh;

import android.graphics.*;
import android.util.SparseArray;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import java.util.ArrayList;

/** Independent fingers for both sticks, triggers and buttons. All coordinates are local. */
final class TouchPad extends View {
    private static final int MOVE = -1, LOOK = -2, DPAD = -3, GEAR = -4;
    private static final int WHITE = 0xfff1f4e8, LIME = 0xffc9eb80;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Game game;
    private final ArrayList<Zone> zones = new ArrayList<>();
    private final SparseArray<Zone> fingers = new SparseArray<>();
    private boolean enabled, modern, gearHidden;
    private TouchPositions positions;
    private java.util.Map<String,String> layoutDraft;
    private String layoutKey;
    private Zone dragging;
    private float offsetX, offsetY;
    private View editorBar;
    private boolean editorBarLow;
    private int editorPointer;
    private final Runnable hideGear = () -> { gearHidden=true; invalidate(); };
    private void revealGear() {
        removeCallbacks(hideGear);
        gearHidden=false;
        if (!enabled) postDelayed(hideGear,4000);
        invalidate();
    }
    private float opacity, scale, unit;
    private int left, right, top, bottom;
    private final RectF rect = new RectF();

    private static class Zone {
        final int id;
        final String label;
        float x,y;
        final float radius;
        float dx, dy;
        int owner = -1;
        Zone(int id, String label, float x, float y, float r) {
            this.id=id; this.label=label; this.x=x; this.y=y; radius=r;
        }
        float distance(float px, float py) {
            return (float)Math.hypot(px-x,py-y) / radius;
        }
        void move(float px, float py) {
            float r = radius * .74f;
            dx = (px-x)/r; dy = (py-y)/r;
            float norm = (float)Math.hypot(dx,dy);
            if (norm < .12f) dx=dy=0;
            else { dx /= Math.max(1,norm); dy /= Math.max(1,norm); }
        }
    }
    TouchPad(Game activity) {
        super(activity); game = activity;
        setClickable(true);
        setContentDescription("Game controls and settings");
        paint.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        paint.setTextAlign(Paint.Align.CENTER);
    }
    void configure(boolean show, boolean useModern, int alpha, int size) {
        clear();
        enabled=show; modern=useModern;
        revealGear();
        opacity = Math.max(.2f, Math.min(1, alpha/100f));
        scale = Math.max(.8f, Math.min(1.15f, size/100f));
        layoutPad();
    }
    @Override public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        if (insets.getDisplayCutout() != null) {
            left=insets.getDisplayCutout().getSafeInsetLeft();
            right=insets.getDisplayCutout().getSafeInsetRight();
            top=insets.getDisplayCutout().getSafeInsetTop();
            bottom=insets.getDisplayCutout().getSafeInsetBottom();
        } else left=right=top=bottom=0;
        layoutPad();
        return insets;
    }
    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { layoutPad(); }
    private void add(int id, String label, float x, float y, float radius) {
        zones.add(new Zone(id,label,x,y,radius*unit*(id==GEAR ? 1 : scale)));
    }
    private void layoutPad() {
        clear(); zones.clear();
        float w=getWidth()-left-right, h=getHeight()-top-bottom;
        if (w<=0 || h<=0) return;
        unit=Math.min(h,w/1.78f);
        float u=unit, end=left+w, base=top+h, mid=left+w*.5f;
        // Leave the health bar at the top center unobstructed.
        add(GEAR,"",mid+.292f*u,top+.087f*u,.058f);
        if (enabled) {
            add(4,"START",mid-.292f*u,top+.087f*u,.067f);
            add(9,modern?"LT":"L",left+.145f*u,top+.122f*u,.083f);
            add(10,modern?"RT":"R",end-.145f*u,top+.122f*u,.083f);
            if (modern) add(11,"RB",end-.145f*u,top+.329f*u,.075f);
            add(MOVE,"",left+.218f*u,base-.230f*u,.163f);
            add(DPAD,"",left+.218f*u,base-.613f*u,.143f);
            float fx=end-.249f*u, fy=base-.285f*u, gap=.149f*u;
            add(0,"A",fx,fy+gap,.080f);
            add(1,"B",fx+gap,fy,.080f);
            add(2,"X",fx-gap,fy,.080f);
            add(3,"Y",fx,fy-gap,.080f);
            if (modern) add(LOOK,"",end-.698f*u,base-.230f*u,.150f);
        }
        layoutKey=TouchPositions.key(modern,w,h);
        String raw=layoutDraft!=null && layoutDraft.containsKey(layoutKey)
                ? layoutDraft.get(layoutKey) : Game.nativeGet(layoutKey,"default");
        positions=new TouchPositions(raw);
        for(Zone z:zones) {
            float[] point=positions.get(z.id);
            if(point==null) continue;
            z.x=TouchPositions.clamp(left+w*point[0],left,w,z.radius);
            z.y=TouchPositions.clamp(top+h*point[1],top,h,z.radius);
        }
        invalidate();
    }

    void edit(java.util.Map<String,String> draft, View bar, boolean useModern, int size) {
        layoutDraft=draft;
        editorBar=bar;
        configure(true,useModern,85,size);
    }
    void resetPositions() {
        if(layoutKey==null) return;
        layoutDraft.put(layoutKey,"default");
        layoutPad();
    }
    private boolean drag(MotionEvent e) {
        int a=e.getActionMasked();
        if(a==MotionEvent.ACTION_DOWN) {
            float nearest=1.2f;
            for(Zone z:zones) {
                float distance=z.distance(e.getX(),e.getY());
                if(distance<nearest) { nearest=distance; dragging=z; }
            }
            if(dragging!=null) {
                editorPointer=e.getPointerId(0);
                offsetX=dragging.x-e.getX(); offsetY=dragging.y-e.getY();
                editorBar.setVisibility(INVISIBLE);
                dragging.owner=editorPointer;
                invalidate();
            }
        }
        if(dragging==null) return true;
        int index=e.findPointerIndex(editorPointer);
        if(a==MotionEvent.ACTION_CANCEL || index<0) { layoutPad(); return true; }
        float w=getWidth()-left-right, h=getHeight()-top-bottom;
        Zone z=dragging;
        z.x=TouchPositions.clamp(e.getX(index)+offsetX,left,w,z.radius);
        z.y=TouchPositions.clamp(e.getY(index)+offsetY,top,h,z.radius);
        invalidate();
        if(a==MotionEvent.ACTION_UP || (a==MotionEvent.ACTION_POINTER_UP && index==e.getActionIndex())) {
            for(Zone other:zones) {
                if(z!=other && Math.hypot(z.x-other.x,z.y-other.y)<.83f*(z.radius+other.radius)) {
                    layoutPad();
                    android.widget.Toast.makeText(game,"Leave space between controls",android.widget.Toast.LENGTH_SHORT).show();
                    return true;
                }
            }
            positions.move(z.id,(z.x-left)/w,(z.y-top)/h);
            layoutDraft.put(layoutKey,positions.encode());
            z.owner=-1; dragging=null;
            editorBar.setVisibility(VISIBLE);
            // Move the toolbar away from a button dropped underneath it.
            if (Math.abs(z.y-editorBar.getY()-editorBar.getHeight()/2f)<z.radius+editorBar.getHeight()/2f)
                moveBar();
        }
        return true;
    }
    void moveBar() {
        editorBarLow=!editorBarLow;
        editorBar.setTranslationY(editorBarLow?getHeight()*.235f:0);
    }
    void clear() {
        for (Zone z:zones) { z.owner=-1; z.dx=z.dy=0; }
        fingers.clear();
        dragging=null;
        if(editorBar!=null) editorBar.setVisibility(VISIBLE);
        Game.nativeTouch(-1,0,0,0,0);
        invalidate();
    }
    private void publish() {
        int mask=0;
        float x=0,y=0,rx=0,ry=0;
        for(int i=0;i<fingers.size();++i) {
            Zone z=fingers.valueAt(i);
            if(z.id>=0) mask |= 1<<z.id;
            if(z.id==MOVE) { x=z.dx; y=z.dy; }
            if(z.id==LOOK) { rx=z.dx*Math.abs(z.dx); ry=z.dy*Math.abs(z.dy); }
            if(z.id==DPAD) {
                if(z.dy<-.32f) mask|=1<<5;
                if(z.dy>.32f) mask|=1<<6;
                if(z.dx<-.32f) mask|=1<<7;
                if(z.dx>.32f) mask|=1<<8;
            }
        }
        Game.nativeTouch(mask,x,y,rx,ry);
        invalidate();
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
        if(editorBar!=null) return drag(e);
        int a=e.getActionMasked(), i=e.getActionIndex();
        if(a==MotionEvent.ACTION_DOWN && gearHidden) { revealGear(); return true; }
        if(a==MotionEvent.ACTION_CANCEL) { clear(); return true; }
        if(a==MotionEvent.ACTION_DOWN || a==MotionEvent.ACTION_POINTER_DOWN) {
            Zone hit=null; float nearest=1.24f;
            for(Zone z:zones) {
                float dist=z.distance(e.getX(i),e.getY(i));
                if(z.owner<0 && dist<nearest) { hit=z; nearest=dist; }
            }
            if(hit==null) return enabled || a==MotionEvent.ACTION_POINTER_DOWN;
            if(hit.id==GEAR) { game.openSettings(); return true; }
            hit.owner=e.getPointerId(i);
            fingers.put(hit.owner,hit);
        }
        if(a==MotionEvent.ACTION_UP || a==MotionEvent.ACTION_POINTER_UP) {
            int id=e.getPointerId(i); Zone z=fingers.get(id);
            if(z!=null) { z.owner=-1; z.dx=z.dy=0; fingers.remove(id); }
        }
        for(int n=0;n<e.getPointerCount();++n) {
            Zone z=fingers.get(e.getPointerId(n));
            if(z!=null) z.move(e.getX(n),e.getY(n));
        }
        publish();
        return true;
    }
    private void ink(int color, float alpha, float stroke) {
        paint.setStyle(stroke==0 ? Paint.Style.FILL : Paint.Style.STROKE);
        paint.setStrokeWidth(stroke);
        paint.setColor(color); paint.setAlpha(Math.round(255*alpha));
    }
    @Override protected void onDraw(Canvas c) {
        if(gearHidden) return;
        for(Zone z:zones) {
            float x=z.x,y=z.y,r=z.radius;
            boolean held=z.owner>=0;
            float a=z.id==GEAR ? .69f : held ? .95f : opacity;
            int color=held?LIME:WHITE;
            ink(held?0xff475f2e:0xff101913,a*.74f,0);
            c.drawCircle(x,y,r,paint);
            ink(color,a*.85f,Math.max(1.4f,unit*.004f));
            c.drawCircle(x,y,r,paint);
            if(z.id==MOVE || z.id==LOOK) {
                ink(color,a*.69f,0);
                c.drawCircle(x+z.dx*r*.51f,y+z.dy*r*.51f,r*.41f,paint);
            } else if(z.id==DPAD) {
                for(int i=0;i<4;++i) {
                    c.save(); c.rotate(i*90,x,y);
                    float d=i==0?-z.dy:i==1?z.dx:i==2?z.dy:-z.dx;
                    ink(d>.32f?LIME:WHITE,d>.32f?1:a*.85f,0);
                    rect.set(x-r*.215f,y-r*.85f,x+r*.215f,y-r*.19f);
                    c.drawRoundRect(rect,r*.055f,r*.055f,paint);
                    c.restore();
                }
            } else if(z.id==GEAR) {
                ink(color,a,r*.24f);
                c.drawCircle(x,y,r*.42f,paint);
                for(int i=0;i<8;++i) {
                    c.save(); c.rotate(i*45,x,y);
                    c.drawLine(x,y-r*.51f,x,y-r*.71f,paint); c.restore();
                }
            } else {
                ink(color,a,0);
                paint.setTextSize(r*(z.id==4?.48f:z.label.length()>1?.73f:1.04f));
                c.drawText(z.label,x,y-(paint.ascent()+paint.descent())*.5f,paint);
            }
        }
    }
}
