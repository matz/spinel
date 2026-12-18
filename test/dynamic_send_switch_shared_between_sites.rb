# A send by a name the run gives switches over the program's method names;
# sends that switch alike share one copy of that switch, and each still
# answers as its own call would.

class Req
  def initialize(path) = @path = path
  def path = @path
  def verb = "GET"
  def host = "example.com"
  def scale(n) = @path.size * n
end

class Other
  def path = "/other"
  def size = 3
  def scale(n) = n + 100
end

class Ghost
  def method_missing(name, *args) = "ghost #{name} #{args.size}"
  def respond_to_missing?(name, priv = false) = true
end

class Route
  def initialize(constraints) = @constraints = constraints

  def matches?(request)
    @constraints.all? do |method, value|
      case value
      when String then value == request.send(method).to_s
      when Array then value.include?(request.send(method))
      when true then !request.send(method).nil?
      else value === request.send(method)
      end
    end
  end

  def read(obj, name) = obj.send(name)
  def read_again(obj, name) = obj.send(name)
  def scaled(obj, name, n) = obj.send(name, n)
  def scaled_again(obj, name, n) = obj.send(name, n)
  def pub(obj, name) = obj.public_send(name)
  def own(name) = send(name)
  def label = "route"
end

r = Route.new({ path: "/a", verb: ["GET", "POST"], host: true })
puts r.matches?(Req.new("/a"))
puts r.matches?(Req.new("/b"))
puts r.read(Req.new("/x"), :path)
puts r.read_again(Other.new, :size)
puts r.read(Other.new, :path)
puts r.scaled(Req.new("/abc"), :scale, 2)
puts r.scaled_again(Other.new, :scale, 2)
puts r.pub(Req.new("/p"), :verb)
puts r.own(:label)
puts r.read(Ghost.new, :anything)
puts r.scaled(Ghost.new, :more, 1)
begin
  r.read(Other.new, :verb)
rescue NoMethodError => e
  puts e.message
end
begin
  r.scaled(Req.new("/q"), :path, 1)
rescue ArgumentError => e
  puts e.message
end
