package org.dreamcomp.armymensh;

import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.*;
import android.widget.*;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.Map;

/** A landscape touch and gamepad view of the Dreamcomp settings draft. */
final class GameSettings extends FrameLayout {
    private static final int INK=0xff121a17, PAPER=0xffeff4e9, ACCENT=0xffc1e77c, MUTED=0xffb2c0b8;
    private static final String[] TABS={"Controls","Graphics","Sound","General"};
    private static final String[] HELP={"Auto hides touch buttons when a controller is connected.",
        "Expanded widens the view up to 16:9.","Softened rounds off the loudest peaks.",
        "Frame rate and timing take effect next launch."};
    private final Game game;
    private final float unit;
    private final LinkedHashMap<String,String> draft = new LinkedHashMap<>();
    private final ArrayList<Row> rows = new ArrayList<>();
    private final TextView[] tabs = new TextView[TABS.length];
    private final LinearLayout body;
    private final ScrollView scroll;
    private final TextView help, quit, apply, cancel, edit;
    private final LinearLayout panel;
    private FrameLayout editor;
    private LinkedHashMap<String,String> edited;
    private int tab=0, cursor=-1;
    private boolean saving, confirming;
    private final String previousLayout;

    private int dp(float v) { return Math.round(v*unit); }
    private GradientDrawable bg(int color,float radius) {
        GradientDrawable d=new GradientDrawable(); d.setColor(color); d.setCornerRadius(dp(radius)); return d;
    }
    private TextView label(String s,int color,float size,boolean bold) {
        TextView v=new TextView(game);
        v.setText(s); v.setTextColor(color);
        v.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, dp(size));
        v.setGravity(Gravity.CENTER_VERTICAL); v.setIncludeFontPadding(false);
        v.setTypeface(Typeface.create(bold?"sans-serif-medium":"sans-serif", Typeface.NORMAL));
        return v;
    }
    private LinearLayout box(int direction) {
        LinearLayout l=new LinearLayout(game); l.setOrientation(direction); return l;
    }
    private static LinearLayout.LayoutParams weight(int w,int h) {
        return new LinearLayout.LayoutParams(w,h,1f);
    }
    private TextView button(String text,int fg,int color,Runnable action) {
        TextView v=label(text,fg,14,true); v.setGravity(Gravity.CENTER);
        v.setBackground(bg(color,7));
        v.setOnTouchListener((view,event)->{
            view.setAlpha(event.getActionMasked()==MotionEvent.ACTION_DOWN ? .65f : 1f);
            return false;
        });
        v.setOnClickListener(e->action.run());
        return v;
    }
    GameSettings(Game g) {
        super(g); game=g;
        previousLayout=g.layout;
        float w=g.getResources().getDisplayMetrics().widthPixels;
        float h=g.getResources().getDisplayMetrics().heightPixels;
        unit=Math.min(Math.min(w/590f,h/338f),getResources().getDisplayMetrics().density*1.26f);
        setBackgroundColor(0x99040907); setClickable(true); setFocusableInTouchMode(true);
        panel=box(LinearLayout.VERTICAL);
        panel.setBackground(bg(0xfa141e1b,14));
        panel.setPadding(dp(18),dp(12),dp(18),dp(14));
        addView(panel,new FrameLayout.LayoutParams(Math.min(dp(695),(int)(w*.94f)),
            Math.min(dp(432),(int)(h*.94f)),Gravity.CENTER));
        LinearLayout head=box(LinearLayout.HORIZONTAL);
        head.addView(label("Settings",PAPER,23,true), weight(0,-1));
        quit=button("Exit game",0xffffbc9e,0xff352b25,this::exit);
        edit=button("Edit touch layout",ACCENT,0xff303e39,this::editLayout);
        head.addView(edit,dp(142),dp(34));
        head.addView(new View(game),dp(8),1);
        head.addView(quit,dp(104),dp(34));
        panel.addView(head,-1,dp(42));
        LinearLayout bar=box(LinearLayout.HORIZONTAL);
        bar.setBackground(bg(0xff0b1210,8)); bar.setPadding(dp(3),dp(3),dp(3),dp(3));
        for(int i=0;i<TABS.length;++i) {
            int index=i;
            tabs[i]=button(TABS[i],MUTED,0,()->select(index));
            bar.addView(tabs[i],weight(0,-1));
        }
        panel.addView(bar,-1,dp(42));
        scroll=new ScrollView(g);
        body=box(LinearLayout.VERTICAL);
        scroll.addView(body,-1,-2); panel.addView(scroll,weight(-1,0));
        help=label("",MUTED,12,false); panel.addView(help,-1,dp(34));
        LinearLayout footer=box(LinearLayout.HORIZONTAL);
        cancel=button("Cancel",PAPER,0xff303e39,this::back);
        apply=button("Apply & resume",INK,ACCENT,this::save);
        footer.addView(cancel,weight(0,-1)); footer.addView(new View(g),dp(10),1);
        footer.addView(apply,weight(0,-1)); panel.addView(footer,-1,dp(41));
        select(0);
    }

    private void select(int index) {
        if(saving) return;
        confirming=false; quit.setText("Exit game");
        tab=(index+TABS.length)%TABS.length;
        edit.setVisibility(tab==0 ? VISIBLE : GONE);
        for(int i=0;i<TABS.length;i++) {
            tabs[i].setTextColor(i==tab?INK:MUTED);
            tabs[i].setBackground(bg(i==tab?ACCENT:Color.TRANSPARENT,6));
        }
        body.removeAllViews(); rows.clear(); cursor=-1;
        help.setText(HELP[tab]);
        switch(tab) {
        case 0:
            choice("touch_controls","Touch controls","auto","auto|on|off","Auto|On|Off");
            choice("touch_mode","Touch layout","classic","classic|modern","Classic|Modern");
            if(game.handheld) {
                draft.putIfAbsent("android_layout",previousLayout);
                choice("android_layout","Controller layout",previousLayout,"classic|modern|nintendo","Classic|Modern|Nintendo");
            } else {
                choice("controller_mode","Controller layout","classic","classic|modern","Classic|Modern");
            }
            choice("modern_facing","Modern facing","aim_view","aim_view|fire_view|aim_sarge",
                   "1 · Aim to view|2 · Fire to view|3 · Aim to Sarge");
            slider("touch_opacity","Touch opacity",65,20,100,5);
            slider("touch_size","Touch size",100,80,115,5);
            slider("rumble","Controller rumble",100,0,100,5);
            break;
        case 1:
            choice("scale","Resolution","1","1|2|3|4|5|6|7|8","1×|2×|3×|4×|5×|6×|7×|8×");
            choice("aspect","Aspect ratio","expanded","original|expanded","Original 4:3|Expanded");
            choice("hud_layout","HUD layout","edges","center|edges","Centered|Edges");
            choice("sharp_2d","Sharp 2D graphics","true","true|false","On|Off");
            break;
        case 2:
            slider("volume","Master volume",100,0,100,5);
            choice("clip","Loud sounds","hard","hard|soft","Original|Softened");
            break;
        case 3:
            choice("fps","Frame rate","60","60|auto|120","60|Auto|120");
            choice("frame_timing","Frame timing","display","display|exact","Match display|Exact 59.94 Hz");
            break;
        }
        scroll.scrollTo(0,0);
        highlight();
    }
    private void choice(String key,String name,String fallback,String ids,String labels) {
        rows.add(new Row(key,name,fallback,ids.split("[|]"),labels.split("[|]"),0,0,0));
    }
    private void slider(String key,String name,int fallback,int min,int max,int step) {
        rows.add(new Row(key,name,Integer.toString(fallback),null,null,min,max,step));
    }
    private final class Row {
        final String key;
        final LinearLayout line=box(LinearLayout.HORIZONTAL);
        final TextView value;
        final String[] ids, labels;
        final int min, max, step;
        SeekBar slider;
        int current;
        Row(String k,String name,String fallback,String[] options,String[] shown,int lo,int hi,int delta) {
            key=k; ids=options; labels=shown; min=lo; max=hi; step=delta;
            String selected=draft.containsKey(k)?draft.get(k):Game.nativeGet(k,fallback);
            line.setGravity(Gravity.CENTER_VERTICAL);
            line.setPadding(dp(10),0,dp(5),0);
            line.addView(label(name,PAPER,15,true),weight(0,-1));
            value=label("",ACCENT,14,true); value.setGravity(Gravity.CENTER);
            if(ids!=null) {
                for(int i=0;i<ids.length;i++) if(ids[i].equals(selected)) current=i;
                line.addView(button("‹",PAPER,0xff33453d,()->change(-1)),dp(42),dp(36));
                line.addView(value,dp(130),-1);
                line.addView(button("›",PAPER,0xff33453d,()->change(1)),dp(42),dp(36));
                line.setOnClickListener(v->change(1));
            } else {
                try { current=Integer.parseInt(selected); } catch(NumberFormatException e) { current=lo; }
                current=Math.max(min,Math.min(max,current));
                slider=new SeekBar(game);
                slider.setMax((max-min)/step); slider.setProgress((current-min)/step);
                slider.setProgressTintList(android.content.res.ColorStateList.valueOf(ACCENT));
                slider.setThumbTintList(android.content.res.ColorStateList.valueOf(ACCENT));
                slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                    public void onProgressChanged(SeekBar b,int pos,boolean user) {
                        if(user && !saving) { current=min+pos*step; show(); }
                    }
                    public void onStartTrackingTouch(SeekBar b) {}
                    public void onStopTrackingTouch(SeekBar b) {}
                });
                line.addView(slider,dp(162),-1); line.addView(value,dp(52),-1);
            }
            body.addView(line,-1,dp(48)); show();
        }
        void change(int dir) {
            if(saving) return;
            if(confirming) { confirming=false; highlight(); help.setText(HELP[tab]); }
            if(ids==null) {
                current=Math.min(max,Math.max(min,current+step*dir));
                slider.setProgress((current-min)/step);
            } else if ("scale".equals(key)) current=Math.max(0,Math.min(ids.length-1,current+dir));
            else current=(current+ids.length+dir)%ids.length;
            show();
            if(key.equals("modern_facing"))
                help.setText(current==0?"Fire where Sarge faces. Aim turns him toward the view.":
                    current==2?"Fire where Sarge faces. Aim turns the camera to follow him.":
                    "Firing or aiming turns Sarge toward the view.");
            else if(key.equals("touch_mode") || key.equals("android_layout") || key.equals("controller_mode"))
                help.setText("modern".equals(draft.get(key))?"Move freely with the left stick and look with the right. RB quick-zooms while aiming.":
                    "nintendo".equals(draft.get(key))?"Nintendo matches the printed letters on the handheld.":
                    "Classic keeps the original Dreamcast controls.");
        }
        void show() {
            value.setText(ids==null?current+"%":labels[current]);
            draft.put(key,ids==null?Integer.toString(current):ids[current]);
        }
    }
    private void highlight() {
        for(int i=0;i<rows.size();i++) {
            View v=rows.get(i).line;
            v.setBackground(bg(cursor==i?0xff364d3d:(i%2==0?0x182f493e:0x44374a42),5));
            if(cursor==i) v.requestRectangleOnScreen(new android.graphics.Rect(0,0,v.getWidth(),v.getHeight()));
        }
        int n=rows.size();
        cancel.setText(cursor==n?"›  Cancel":"Cancel");
        apply.setText(cursor==n+1?"›  Apply & resume":"Apply & resume");
        quit.setText(confirming?"Exit now?":cursor==n+2?"›  Exit game":"Exit game");
    }
    private void editLayout() {
        if(saving || editor!=null) return;
        confirming=false; highlight();
        edited=new LinkedHashMap<>(draft);
        editor=new FrameLayout(game);
        TouchPad preview=new TouchPad(game);
        editor.addView(preview,-1,-1);
        LinearLayout tools=box(LinearLayout.VERTICAL);
        tools.setPadding(dp(8),dp(5),dp(8),dp(8));
        tools.setBackground(bg(0xf415211c,12));
        tools.addView(button("Drag controls  ·  Tap here to move this bar",PAPER,0,preview::moveBar),-1,dp(32));
        LinearLayout actions=box(LinearLayout.HORIZONTAL);
        actions.addView(button("Reset",0xffffbc9e,0xff352b25,preview::resetPositions),weight(0,-1));
        actions.addView(new View(game),dp(6),1);
        actions.addView(button("Cancel",PAPER,0xff303e39,()->closeEditor(false)),weight(0,-1));
        actions.addView(new View(game),dp(6),1);
        actions.addView(button("Done",INK,ACCENT,()->closeEditor(true)),weight(0,-1));
        tools.addView(actions,-1,dp(38));
        editor.addView(tools,new FrameLayout.LayoutParams(dp(308),-2,Gravity.CENTER));
        preview.edit(edited,tools,"modern".equals(draft.get("touch_mode")),
                Integer.parseInt(draft.get("touch_size")));
        panel.setVisibility(INVISIBLE);
        addView(editor,-1,-1);
        preview.requestApplyInsets();
    }
    private void closeEditor(boolean accept) {
        if(accept) draft.putAll(edited);
        edited=null;
        removeView(editor); editor=null;
        panel.setVisibility(VISIBLE); requestFocus();
        help.setText(accept ? "Apply & resume saves your layout for this screen and control style." : HELP[tab]);
    }
    void back() {
        if(editor!=null) { closeEditor(false); return; }
        if(saving) return;
        if(confirming) { confirming=false; highlight(); help.setText(HELP[tab]); }
        else game.resumeGame();
    }
    private void exit() {
        if(saving) return;
        if(confirming) { saving=true; Game.nativeExit(); return; }
        cursor=rows.size()+2; confirming=true; highlight();
        help.setText("Unsaved progress will be lost. Press Exit now to return to Play.");
    }
    private void save() {
        if(saving) return;
        if(game.handheld) draft.put("controller_mode_p1","modern".equals(draft.get("android_layout"))?"modern":"classic");
        else draft.put("controller_mode_p1","inherit");
        ArrayList<String> pairs=new ArrayList<>();
        for(Map.Entry<String,String> e:draft.entrySet()) { pairs.add(e.getKey()); pairs.add(e.getValue()); }
        saving=true;
        Game.nativeSave(pairs.toArray(new String[0]));
        post(new Runnable() {
            @Override public void run() {
                if (!isAttachedToWindow() || game.isFinishing()) return;
                int status=Game.nativeStatus();
                if(status==1) { postDelayed(this,25); return; }
                saving=false;
                if(status!=2) { help.setText("Could not save settings. Check storage and try again."); return; }
                if(game.handheld) {
                    game.layout=draft.get("android_layout");
                    if(!game.layout.equals(previousLayout)) Picker.saveLayout(game,game.layout);
                }
                game.resumeGame();
            }
        });
    }
    boolean handle(KeyEvent e) {
        int k=e.getKeyCode();
        final int n=rows.size();
        // Match the active RG DS layout until Apply commits the draft.
        if (game.handheld && "classic".equals(previousLayout) && e.getDevice()!=null &&
                e.getDevice().getVendorId()==0x484b && e.getDevice().getProductId()==0x1101) {
            if (k==KeyEvent.KEYCODE_BUTTON_A) k=KeyEvent.KEYCODE_BUTTON_B;
            else if (k==KeyEvent.KEYCODE_BUTTON_B) k=KeyEvent.KEYCODE_BUTTON_A;
        }
        if(k==KeyEvent.KEYCODE_VOLUME_UP || k==KeyEvent.KEYCODE_VOLUME_DOWN ||
                k==KeyEvent.KEYCODE_VOLUME_MUTE) return false;
        if(e.getAction()!=KeyEvent.ACTION_DOWN || saving) return true;
        if(editor!=null) {
            if(e.getRepeatCount()==0) {
                if(k==KeyEvent.KEYCODE_BUTTON_B) closeEditor(false);
                else if(k==KeyEvent.KEYCODE_BUTTON_A || k==KeyEvent.KEYCODE_BUTTON_START ||
                        k==KeyEvent.KEYCODE_ENTER) closeEditor(true);
            }
            return true;
        }
        if (confirming && k!=KeyEvent.KEYCODE_BUTTON_A && k!=KeyEvent.KEYCODE_ENTER &&
                k!=KeyEvent.KEYCODE_DPAD_CENTER && k!=KeyEvent.KEYCODE_BUTTON_B) {
            confirming=false;
            highlight();
            help.setText(HELP[tab]);
        }
        switch(k) {
        case KeyEvent.KEYCODE_BUTTON_X: if(tab==0 && e.getRepeatCount()==0) editLayout(); break;
        case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_Q: select(tab-1); break;
        case KeyEvent.KEYCODE_BUTTON_R1: case KeyEvent.KEYCODE_E: select(tab+1); break;
        case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_DPAD_DOWN:
            cursor=Math.floorMod(cursor+(k==KeyEvent.KEYCODE_DPAD_UP?-1:1)+1,n+4)-1;
            confirming=false; help.setText(HELP[tab]); highlight(); break;
        case KeyEvent.KEYCODE_DPAD_LEFT: case KeyEvent.KEYCODE_DPAD_RIGHT:
            int dir=k==KeyEvent.KEYCODE_DPAD_LEFT?-1:1;
            if(cursor<0) select(tab+dir);
            else if(cursor<n) rows.get(cursor).change(dir);
            else { cursor=cursor==n?n+1:n; highlight(); }
            break;
        case KeyEvent.KEYCODE_BUTTON_B: if(e.getRepeatCount()==0) back(); break;
        case KeyEvent.KEYCODE_BUTTON_START: if(e.getRepeatCount()==0) save(); break;
        case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_DPAD_CENTER:
            if(e.getRepeatCount()!=0) break;
            if(cursor<0) { cursor=0; highlight(); }
            else if(cursor<n) rows.get(cursor).change(1);
            else if(cursor==n) back();
            else if(cursor==n+1) save();
            else exit();
            break;
        default: break;
        }
        return true;
    }
}
