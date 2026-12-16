package org.dreamcomp.armymensh;

// Host JVM regression checks for layout storage, aspect changes and safe bounds.
public final class TestTouchPositions {
    public static void main(String[] args) {
        String inner=TouchPositions.key(false,2448,1848);
        String cover=TouchPositions.key(false,1972,1248);
        assert !inner.equals(cover);
        assert !inner.equals(TouchPositions.key(true,2448,1848));
        assert inner.equals(TouchPositions.key(false,640,480));
        TouchPositions initial=new TouchPositions("default");
        initial.move(-4,.63f,.1f);
        initial.move(1,.942f,.51f);
        TouchPositions copy=new TouchPositions(initial.encode());
        assert copy.get(-4)[0]==.63f && copy.get(1)[1]==.51f;
        assert copy.get(0)==null;
        assert TouchPositions.clamp(0,15,250,30)==45;
        assert TouchPositions.clamp(300,15,250,30)==235;
        assert new TouchPositions("0,NaN,.5|1,2,1|,|bad").encode().equals("default");
        System.out.println("Layout profiles, clamping and round trips passed");
    }
}
