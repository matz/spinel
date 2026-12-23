require "set"
class H
  def initialize = @x = :upcase
  def go = @x.to_proc
end
pr = H.new.go
p pr.call("abc")
p pr.class
