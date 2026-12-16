# A send by a name the run gives, inside a block, whose arms read what the
# block captured (a parameter of the method), and pass a block literal that
# captures nothing; and a default argument's lambda expanded at each call.
class Fmt
  def self.fmt(s, gen = lambda { |n| "-" * n }) = gen.call(s)
end

class Req
  def tag(s) = "<#{s}>"
  def wrap(s) = yield(s)
  def width = Fmt.fmt(2)
end

class Other
  def tag(s) = "[#{s}]"
  def wrap(s) = yield(s + s)
  def width = Fmt.fmt(3)
end

class Route
  def initialize(names) = @names = names

  def matches?(reqs, sep)
    out = []
    blk = proc do |req|
      @names.each do |nm|
        case sep.size
        when 0 then out << req.send(nm, sep) { |x| x.size }
        when 1 then out << req.send(nm, sep) { |x| x.size }
        when 2 then out << req.send(nm, sep) { |x| x.size }
        else out << req.send(nm, sep) { |x| x.size * 10 }
        end
      end
    end
    reqs.each { |r| blk.call(r) }
    out
  end
end

p Route.new([:tag, :wrap]).matches?([Req.new, Other.new], "")
p Route.new([:tag, :wrap]).matches?([Req.new, Other.new], "!")
p Route.new([:tag, :wrap]).matches?([Other.new], "ab")
p Route.new([:wrap]).matches?([Req.new], "abc")
p Fmt.fmt(1), Fmt.fmt(4, lambda { |n| "+" * n }), Req.new.width, Other.new.width
begin
  Route.new([:width]).matches?([Req.new], "!")
rescue ArgumentError => e
  puts e.message
end

# a default argument's lambda that captures self, expanded at each call
class Marker
  def initialize(t) = @t = t
  def mark = @t
  def fmt(s, gen = lambda { |n| mark * n }) = gen.call(s)

  def run(k)
    acc = []
    [1, 2].each { |i| acc << fmt(i + k) }
    acc << fmt(k)
    acc << fmt(k, lambda { |n| "+" * n })
    acc
  end
end

p Marker.new("-").run(1)
p Marker.new("=").run(2)
