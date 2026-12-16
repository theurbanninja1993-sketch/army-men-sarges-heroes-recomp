package org.dreamcomp.armymensh;

import java.util.Map;
import java.util.TreeMap;

// Store only moved centers, relative to the safe rectangle. A foldable can
// keep different arrangements for its cover and unfolded displays.
final class TouchPositions {
    private final TreeMap<Integer,float[]> points=new TreeMap<>();
    static String key(boolean modern,float width,float height) {
        return "touch_layout_"+(modern?"modern":"classic")+(width>height*1.5f?"_wide":"_compact");
    }
    TouchPositions(String raw) {
        for(String point:raw.split("\\|")) {
            String[] parts=point.split(",");
            if(parts.length!=3) continue;
            try {
                int id=Integer.parseInt(parts[0]);
                float x=Float.parseFloat(parts[1]), y=Float.parseFloat(parts[2]);
                if(id>=-4 && id<=11 && x>=0 && x<=1 && y>=0 && y<=1)
                    points.put(id,new float[]{x,y});
            } catch(NumberFormatException ignored) { /* Keep the default for this button. */ }
        }
    }
    static float clamp(float center,float edge,float size,float radius) {
        return Math.max(edge+radius,Math.min(edge+size-radius,center));
    }
    void move(int id,float x,float y) { points.put(id,new float[]{x,y}); }
    float[] get(int id) { return points.get(id); }
    String encode() {
        StringBuilder s=new StringBuilder();
        for(Map.Entry<Integer,float[]> e:points.entrySet()) {
            if(s.length()>0) s.append('|');
            s.append(e.getKey()).append(',').append(e.getValue()[0]).append(',').append(e.getValue()[1]);
        }
        return s.length()==0 ? "default" : s.toString();
    }
}
