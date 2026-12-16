package org.dreamcomp.armymensh;

import android.app.Activity;
import android.content.Intent;
import android.content.Context;
import android.util.AtomicFile;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.net.Uri;
import android.widget.*;
import java.io.*;
import java.nio.file.*;
import android.view.View;
import java.util.concurrent.Executors;
import java.util.concurrent.ExecutorService;

public final class Picker extends Activity {
    static { System.loadLibrary("disc_check"); }
    private static native String checkDisc(String path);
    private static final ExecutorService files=Executors.newSingleThreadExecutor();
    private static final String USA="USA", PAL="PAL";
    private final boolean handheld="RG DS".equals(android.os.Build.MODEL);
    private LaunchView view;
    private Layout layout=Layout.CLASSIC;
    private String selected;
    private boolean busy, usaReady, palReady;
    private enum Layout {
        CLASSIC("classic", "Classic", "Dreamcast positions   •   B confirms   •   A cancels   •   Either shoulder pair"),
        MODERN("modern", "Modern", "Free movement   •   Right stick camera   •   L2 aim   •   R2 fire"),
        NINTENDO("nintendo", "Nintendo", "Printed letters   •   A confirms   •   B cancels   •   Either shoulder pair");

        final String id, label, hint;
        Layout(String id, String label, String hint) {
            this.id = id;
            this.label = label;
            this.hint = hint;
        }
        static Layout load(SharedPreferences prefs) {
            String saved = prefs.getString("controls", "");
            for (Layout value : values()) if (value.id.equals(saved)) return value;
            // Keep the selection from the original two-layout picker.
            return prefs.getBoolean("modern", false) ? MODERN : CLASSIC;
        }
    }
    // SDL runs in another process. SharedPreferences caches would leave
    // the picker stale after an in-game layout change.
    static void saveLayout(Context context, String id) {
        AtomicFile file = new AtomicFile(new File(context.getFilesDir(), "gamepad-layout"));
        FileOutputStream stream = null;
        try {
            stream = file.startWrite();
            stream.write(id.getBytes(java.nio.charset.StandardCharsets.UTF_8));
            file.finishWrite(stream);
        } catch (IOException e) {
            if (stream != null) file.failWrite(stream);
            Toast.makeText(context, "Could not remember layout", Toast.LENGTH_SHORT).show();
        }
    }
    private File disc(String region) {
        return new File(getFilesDir(), PAL.equals(region) ? "game-pal.chd" : "game.chd");
    }
    private void choose(String region) {
        selected=region;
        getPreferences(MODE_PRIVATE).edit().putString("region",region).apply();
        message(null);
        refresh();
    }
    private void message(String text) {
        view.message.setText(text);
        view.message.setVisibility(text==null ? View.GONE : View.VISIBLE);
    }
    private void enable(View button,boolean enabled) {
        button.setEnabled(enabled);
        button.setAlpha(enabled ? 1f : .42f);
    }
    private void refresh() {
        boolean pal=PAL.equals(selected);
        boolean playable=pal ? palReady : usaReady;
        enable(view.usa,!busy && usaReady);
        enable(view.pal,!busy && palReady);
        enable(view.play,!busy && playable);
        enable(view.open,!busy);
        enable(view.log,!busy && new File(getFilesDir(),"last-run.txt").isFile());
        view.usa.setSelected(!pal && playable);
        view.pal.setSelected(pal && playable);
        view.detail.setText(!playable ? "Import a USA or European CHD." :
                pal ? "PAL preview  ·  English / 60 Hz" : "NTSC  ·  English / 60 Hz");
        view.mode.setText("Controls  ·  "+layout.label);
        if(handheld) view.hint.setText(layout.hint);
        view.progress.setVisibility(busy ? View.VISIBLE : View.GONE);
    }
    @Override protected void onResume() {
        super.onResume();
        if(handheld) {
            try {
                String id=new String(new AtomicFile(new File(getFilesDir(),"gamepad-layout")).readFully(),
                        java.nio.charset.StandardCharsets.UTF_8);
                for(Layout item:Layout.values()) if(item.id.equals(id)) layout=item;
            } catch(IOException ignored) { /* Previous launcher preference */ }
        }
        refresh();
    }
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        view=new LaunchView(this,handheld);
        setContentView(view);
        layout=Layout.load(getPreferences(MODE_PRIVATE));
        view.usa.setOnClickListener(v->choose(USA));
        view.pal.setOnClickListener(v->choose(PAL));
        view.mode.setOnClickListener(v->{
            Layout[] options=Layout.values();
            layout=options[(layout.ordinal()+1)%options.length];
            saveLayout(this,layout.id);
            refresh();
        });
        view.play.setOnClickListener(v->{
            message(null);
            startActivity(new Intent(this,PAL.equals(selected) ? PalGame.class : Game.class)
                    .putExtra("controls",layout.id));
        });
        view.open.setOnClickListener(v->startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"),1));
        view.log.setOnClickListener(v->startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("text/plain")
                .putExtra(Intent.EXTRA_TITLE,"sarges-heroes-android.txt"),2));
        busy=true;
        view.progress.setIndeterminate(true);
        refresh();
        files.execute(()->{
            try {
                for(String name:new String[]{"armymensh.toml","hud_overrides.ini",
                        "armymensh_pal_probe.toml","hud_overrides_pal_en60.ini"}) {
                    try(InputStream in=getAssets().open(name)) {
                        Files.copy(in,new File(getFilesDir(),name).toPath(),StandardCopyOption.REPLACE_EXISTING);
                    }
                }
                // The old picker only looked at the CHD magic, so check legacy copies too.
                String first=disc(USA).isFile() ? checkDisc(disc(USA).getPath()) : "";
                if(PAL.equals(first) && !disc(PAL).exists()) {
                    Files.move(disc(USA).toPath(),disc(PAL).toPath(),StandardCopyOption.ATOMIC_MOVE);
                    first="";
                }
                String second=disc(PAL).isFile() ? checkDisc(disc(PAL).getPath()) : "";
                boolean usa=USA.equals(first), pal=PAL.equals(second);
                String error=!first.isEmpty() && !usa ? first : !second.isEmpty() && !pal ? second : null;
                runOnUiThread(()->{
                    usaReady=usa; palReady=pal;
                    String preferred=getPreferences(MODE_PRIVATE).getString("region",USA);
                    selected=pal && (!usa || PAL.equals(preferred)) ? PAL : USA;
                    busy=false; refresh(); message(error);
                    (usa || pal ? view.play : view.open).requestFocus();
                });
            } catch(Exception e) {
                runOnUiThread(()->message("Could not prepare game files. Check storage and reopen the app."));
            }
        });
    }
    @Override protected void onActivityResult(int request,int result,Intent data) {
        super.onActivityResult(request,result,data);
        if(result!=RESULT_OK || data==null || data.getData()==null) return;
        Uri uri=data.getData();
        if(request==2) {
            files.execute(()->{
                try(OutputStream out=getContentResolver().openOutputStream(uri)) {
                    Files.copy(new File(getFilesDir(),"last-run.txt").toPath(),out);
                    runOnUiThread(()->message("Game log exported."));
                } catch(Exception e) { runOnUiThread(()->message("Could not export the game log.")); }
            });
        } else if(request==1) {
            busy=true; view.progress.setIndeterminate(true); refresh();
            message("Copying disc…");
            files.execute(()->importDisc(uri));
        }
    }
    private void importDisc(Uri uri) {
        File tmp=null;
        try {
            tmp=File.createTempFile("incoming-", ".chd",getFilesDir());
            try(android.content.res.AssetFileDescriptor fd=getContentResolver().openAssetFileDescriptor(uri,"r");
                InputStream in=fd.createInputStream(); OutputStream out=new FileOutputStream(tmp)) {
                long size=fd.getLength(), total=0;
                if(size>getFilesDir().getUsableSpace()) throw new IOException("Not enough space for a private copy.");
                byte[] buf=new byte[262144];
                long last=0;
                for(int n;(n=in.read(buf))!=-1;) {
                    out.write(buf,0,n); total+=n;
                    if(total-last >= 4194304) {
                        last=total;
                        final long copied=total;
                        runOnUiThread(()->{
                            if(size>0) {
                                view.progress.setIndeterminate(false);
                                view.progress.setProgress((int)(100*copied/size));
                            }
                            message("Copying disc…  "+(copied>>20)+" MiB");
                        });
                    }
                }
                if(size>=0 && total!=size) throw new IOException("The disc copy was incomplete.");
            }
            runOnUiThread(()->message("Checking game revision…"));
            String region=checkDisc(tmp.getPath());
            if(!USA.equals(region) && !PAL.equals(region)) throw new IOException(region);
            Files.move(tmp.toPath(),disc(region).toPath(),StandardCopyOption.ATOMIC_MOVE,
                    StandardCopyOption.REPLACE_EXISTING);
            runOnUiThread(()->{
                if(USA.equals(region)) usaReady=true; else palReady=true;
                busy=false; choose(region); message("Disc verified. Ready to play.");
                view.play.requestFocus();
            });
        } catch(Exception e) {
            runOnUiThread(()->{
                busy=false; refresh();
                message(e instanceof IOException && e.getMessage()!=null ? e.getMessage() :
                        "Could not import this CHD. Check storage and file access.");
            });
        } finally {
            if(tmp!=null) tmp.delete();
        }
    }
}
