class Base; def send(*a) = "base send #{a.inspect}"; end
class Sub < Base
  alias go send
  def x = "x called"
end
p Sub.new.go(:x)
module M; def send(*a) = "M send #{a.inspect}"; end
class Inc
  include M
  alias go2 send
  def y = "y called"
end
p Inc.new.go2(:y)
