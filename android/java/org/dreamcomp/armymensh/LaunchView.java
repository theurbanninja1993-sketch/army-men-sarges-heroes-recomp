package org.dreamcomp.armymensh;

import android.content.Context;
import android.graphics.*;
import android.graphics.drawable.*;
import android.util.TypedValue;
import android.view.*;
import android.widget.*;

/** Landscape launcher. Sizes follow the usable window, including both foldable screens. */
final class LaunchView extends FrameLayout {
    static final int INK=0xff101914, PAPER=0xfff2f5e9, LIME=0xffc1e77c, MUTED=0xffb8c9bc;
    final TextView play, usa, pal, mode, open, log, message, detail, hint;
    final ProgressBar progress;
    private final LinearLayout content;
    private final float unit;
    private final Paint pen=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path contours=new Path();

    private int px(float value) { return Math.round(value*unit); }
    private GradientDrawable box(int fill,int radius,int border) {
        GradientDrawable d=new GradientDrawable();
        d.setColor(fill); d.setCornerRadius(px(radius));
        if(border!=0) d.setStroke(Math.max(1,px(1.5f)),border);
        return d;
    }
    private TextView label(String s,int size,int color,String face) {
        TextView v=new TextView(getContext());
        v.setText(s); v.setTextColor(color); v.setIncludeFontPadding(false);
        v.setTextSize(TypedValue.COMPLEX_UNIT_PX,px(size));
        v.setTypeface(Typeface.create(face,Typeface.NORMAL));
        v.setGravity(Gravity.CENTER_VERTICAL);
        return v;
    }
    private TextView button(String text,boolean primary) {
        TextView v=label(text,primary?19:14,primary?INK:PAPER,"sans-serif-medium");
        v.setGravity(Gravity.CENTER); v.setClickable(true); v.setFocusable(true);
        v.setAccessibilityDelegate(new AccessibilityDelegate() {
            @Override public void onInitializeAccessibilityNodeInfo(View host,
                    android.view.accessibility.AccessibilityNodeInfo info) {
                super.onInitializeAccessibilityNodeInfo(host,info);
                info.setClassName(Button.class.getName());
            }
        });
        StateListDrawable states=new StateListDrawable();
        states.addState(new int[]{android.R.attr.state_pressed},box(primary?0xff96c951:0xff54705b,9,0));
        states.addState(new int[]{android.R.attr.state_focused},box(primary?0xffdcff9d:0xff364b3d,9,PAPER));
        states.addState(new int[]{android.R.attr.state_selected},box(0xff31472e,9,LIME));
        states.addState(new int[]{},box(primary?LIME:0xff293b32,9,0));
        v.setBackground(states);
        return v;
    }
    private LinearLayout column() {
        LinearLayout l=new LinearLayout(getContext()); l.setOrientation(LinearLayout.VERTICAL);
        l.setGravity(Gravity.CENTER_VERTICAL); return l;
    }
    private void gap(LinearLayout parent,int size) {
        parent.addView(new View(getContext()),px(size),px(size));
    }
    private void pair(LinearLayout parent,View a,View b,int height) {
        LinearLayout row=new LinearLayout(getContext());
        row.addView(a,new LinearLayout.LayoutParams(0,-1,1));
        gap(row,9); row.addView(b,new LinearLayout.LayoutParams(0,-1,1));
        parent.addView(row,-1,px(height));
    }
    LaunchView(Context context,boolean handheld) {
        super(context);
        android.util.DisplayMetrics metrics=getResources().getDisplayMetrics();
        unit=Math.min(metrics.density*1.35f,Math.min(metrics.widthPixels/636f,metrics.heightPixels/348f));
        setBackgroundColor(INK); setWillNotDraw(false);
        content=new LinearLayout(context);
        content.setGravity(Gravity.CENTER_VERTICAL);
        addView(content,new LayoutParams(px(594),-2,Gravity.CENTER));
        LinearLayout left=column(), right=column();
        content.addView(left,px(263),-2); gap(content,15);
        content.addView(right,px(316),-2);
        TextView brand=label("★  ARMY MEN",18,LIME,"sans-serif-black");
        brand.setLetterSpacing(.14f);
        left.addView(brand,-1,px(30)); gap(left,7);
        for(String part:new String[]{"SARGE’S","HEROES"}) {
            TextView title=label(part,56,PAPER,"sans-serif-condensed");
            title.setTypeface(title.getTypeface(),Typeface.BOLD);
            title.setLetterSpacing(-.035f);
            left.addView(title,-1,px(58));
        }
        gap(left,16);
        View bar=new View(context); bar.setBackgroundColor(LIME); left.addView(bar,px(46),px(3));
        gap(left,13);
        hint=label("Tap the gear or press Back for settings.",14,MUTED,"sans-serif");
        left.addView(hint,px(226),-2);
        right.setBackground(box(0xf21a2922,16,0xff35483e));
        right.setPadding(px(18),px(15),px(18),px(16));
        TextView header=label("GAME DISC",12,MUTED,"sans-serif-medium");
        header.setLetterSpacing(.14f); right.addView(header,-1,px(20)); gap(right,8);
        usa=button("USA",false); pal=button("Europe",false); pair(right,usa,pal,42);
        detail=label("",13,MUTED,"sans-serif"); right.addView(detail,-1,px(31));
        play=button("▶   Play",true); right.addView(play,-1,px(50));
        mode=button("",false);
        if(handheld) { gap(right,8); right.addView(mode,-1,px(39)); }
        gap(right,9); open=button("Import CHD",false); log=button("Export log",false);
        pair(right,open,log,42);
        message=label("",13,PAPER,"sans-serif");
        message.setPadding(0,px(9),0,0); message.setVisibility(GONE);
        right.addView(message,-1,-2);
        progress=new ProgressBar(context,null,android.R.attr.progressBarStyleHorizontal);
        progress.setProgressTintList(android.content.res.ColorStateList.valueOf(LIME));
        progress.setVisibility(GONE); right.addView(progress,-1,px(12));
    }
    @Override protected void onSizeChanged(int w,int h,int oldW,int oldH) {
        super.onSizeChanged(w,h,oldW,oldH);
        contours.reset();
        float radius=Math.min(w,h);
        for(int band=1;band<=36;band++) {
            for(int i=0;i<=180;i++) {
                double a=i*Math.PI/90;
                float r=radius*(.03f*band+.045f*(float)Math.sin(3*a+band*.11)+.025f*(float)Math.cos(7*a));
                float x=w*.13f+r*(float)Math.cos(a)*1.45f, y=h*.95f+r*(float)Math.sin(a);
                if(i==0) contours.moveTo(x,y); else contours.lineTo(x,y);
            }
            contours.close();
        }
    }
    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        pen.setStyle(Paint.Style.STROKE); pen.setStrokeWidth(Math.max(1,unit*.8f));
        pen.setColor(0x174e885f); canvas.drawPath(contours,pen);
    }
}
