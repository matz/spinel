class Proxy
  def initialize(o) = @o = o
  def respond_to_missing?(n, all = false) = @o.respond_to?(n, all)
  def method_missing(n, *a, &b) = @o.__send__(n, *a, &b)
end
class Adder
  attr_reader :value
  def initialize(n) = @value = 3.send(n, 4)
end
class Loader
  def self.file(path)
    require path
  end
end
