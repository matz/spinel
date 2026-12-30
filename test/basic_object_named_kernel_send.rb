# A Kernel function sent to a boxed receiver, in a program that names BasicObject:
# only a BasicObject lacks it.
def format_of(r, a, b) = r.__send__(:format, a, b)
def integer_of(r, a) = r.send(:Integer, a)
def puts_of(r, a) = r.__send__(:puts, a)
def complex_of(r, a, b) = r.__send__(:Complex, a, b)
def public_of(r, a) = r.public_send(:Integer, a)
def spread(r, *a) = r.__send__(:sprintf, *a)
objects = [1.5, nil, :a, "x", [1], {a: 1}, String, Object.new]
objects.each do |o|
  p format_of(o, "%03d", 7), integer_of(o, "12"), complex_of(o, 1, 2.5), spread(o, "%d-%d", 1, 2)
  puts_of(o, "shown")
  begin
    public_of(o, "3")
  rescue NoMethodError => e
    puts e.message.sub(/#<.*>/, "")
  end
end
puts_of($stdout, "to an IO")
blank = [BasicObject.new, 1]
[-> (o) { format_of(o, "%d", 1) }, -> (o) { integer_of(o, "1") }, -> (o) { puts_of(o, "one") },
 -> (o) { complex_of(o, 1, 2) }, -> (o) { spread(o, "%d", 1) }].each do |call|
  blank.each do |o|
    p call.call(o)
  rescue NoMethodError => e
    puts e.message
  end
end
