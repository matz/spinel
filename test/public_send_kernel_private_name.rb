# public_send of a name the run gives refuses Kernel's private functions
# (puts, format, ...), on self as on another receiver; send runs them, and
# a class's own public method of the name answers either.
class Foo
  def bar(x) = x * 2
  def go(*args) = public_send(*args)
  def go_kw(*args, **kw) = public_send(*args, **kw)
  def sgo(*args) = send(*args)
end

class Fmt
  def format(*a) = "Fmt#format #{a.inspect}"
  def go(*args) = public_send(*args)
end

names = [:bar, :puts, :format, :sprintf]
pick = ARGV.size
p Foo.new.go(names[pick], 3)
p Foo.new.go_kw(names[pick], 4)
names.drop(1).each do |n|
  begin
    Foo.new.go(n, "%d", 3)
  rescue NoMethodError => e
    puts e.message
  end
  begin
    Foo.new.public_send([n, :bar][pick], "%d", 3)
  rescue NoMethodError => e
    puts e.message
  end
end
p Foo.new.sgo([:format, :bar][pick], "%d", 5)
p Fmt.new.go([:format, :x][pick], "%d", 6)
