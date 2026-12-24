# an absent `&b` is nil: "" from to_s and in an interpolation, "nil" from inspect
def plain(&b) = b.to_s
def interp(&b) = "<#{b}>"
def sent(&b) = b.public_send(:to_s)
def joined(&b) = "a" + b.to_s + b.inspect + "#{b}#{b.nil?}"
def sym(&b) = :"x#{b}"
p plain, interp, sent, joined, sym
p plain(&nil), interp(&nil)

# a block given keeps its form
p plain { 1 }.start_with?("#<Proc:0x"), interp { 1 }.start_with?("<#<Proc:0x")
p interp(&:upcase).end_with?("(&:upcase) (lambda)>>")
p plain { 1 }.encoding == Encoding::BINARY

# an instance variable that holds none
class Holder
  def initialize(on, &b)
    @b = b
    @fiber = Fiber.new { 1 } if on
    @lock = Mutex.new if on
    @meth = 1.method(:+) if on
  end

  def show = p("#{@b}", @b.to_s, @b.inspect, "#{@fiber}", "#{@lock}", "#{@meth}")
  def set? = p("#{@b}".empty?, "#{@fiber}".empty?, "#{@lock}".empty?, "#{@meth}".empty?)
end
Holder.new(false).show
Holder.new(true) { 1 }.set?
