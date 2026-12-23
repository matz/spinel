class Point; end
module Shape; end
p Marshal.load(Marshal.dump(String)), Marshal.load(Marshal.dump(Comparable))
p Marshal.dump(String).bytes.size, Marshal.dump(Comparable)
p Marshal.load(Marshal.dump(Point)).equal?(Point), Marshal.load(Marshal.dump(Shape)) == Shape
p Marshal.load(Marshal.dump(RuntimeError)) == RuntimeError
a = Marshal.load(Marshal.dump([String, Point, String, 1]))
p a, a[0].equal?(a[2])
p Marshal.dump([Point, Point])
p((Marshal.dump(Class.new) rescue $!.class))
p((Marshal.load("\x04\bc\vNoSuch") rescue $!.message))
p((Marshal.load("\x04\bc\x0FComparable") rescue $!.message))
p((Marshal.load("\x04\bm\x0BString") rescue $!.message))
p Marshal.load("\x04\bM\x0BString")
