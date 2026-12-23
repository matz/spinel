# A method that takes a block and defines a method of its own name (or
# another name) in its body: the body runs as written, and the def it
# holds takes effect only where it runs.
class Box
  def each_item
    def each_item = 1 if ARGV.size == 99
    yield "b"
  end

  def show
    each_item { |x| p x }
  end
end
Box.new.show
Box.new.show

class Once
  def each_item
    def each_item = yield("new")
    yield "old"
  end
end
o = Once.new
o.each_item { |x| p x }
o.each_item { |x| p x }

class Guarded
  def each_item
    if ARGV.size == 99
      def each_item = 1
    end
    yield "g"
  end
end
Guarded.new.each_item { |x| p x }
Guarded.new.each_item { |x| p x }

class WithProc
  def each_item(&b)
    def each_item = 1 if ARGV.size == 99
    b.call("p")
  end
end
WithProc.new.each_item { |x| p x }

class Helper
  def run
    def helper = :h if ARGV.size == 99
    yield 1
  end
end
h = Helper.new
h.method(:run).call { |x| p x }
p h.respond_to?(:helper)
begin
  h.helper
rescue NoMethodError => e
  p e.message
end

class Plain
  def run
    def plain_helper = :h
    yield 2
  end
end
pl = Plain.new
p pl.respond_to?(:plain_helper)
pl.method(:run).call { |x| p x }
p pl.respond_to?(:plain_helper)
