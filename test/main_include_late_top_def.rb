module Inner
  def greet = kept
end
include Inner
begin
  greet
rescue NameError => e
  p e.class
end
module Tail
  def kept = 1
end
def kept = 2
include Tail
p greet
