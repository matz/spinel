# A called lambda or proc in a branch of a conditional in a class body runs
# its attribute or visibility word in the body, as a direct call does.
class B
  ARGV.empty? ? (-> { attr_writer :v }.call) : nil
  def v = @v
end
b = B.new
b.v = :x
p b.v

class C
  if ARGV.empty?
    proc { private }.call
  end
  def hidden = 1
end
begin
  C.new.hidden
rescue NoMethodError => e
  p e.message
end

class D
  -> { attr_reader :w }.call unless ARGV.empty?
  def initialize = @w = 2
end
p D.new.respond_to?(:w)
