class Hidden
  private :tap, :then, :yield_self
  def inside
    p tap { |x| p x.equal?(self) }.equal?(self)
    p self.then { 2 }, yield_self { 3 }, self.then.class
    p tap { break :done }
  end
end
h = Hidden.new
h.inside
begin
  h.tap { :outside }
rescue NoMethodError => e
  p e.name
end
p h.send(:then) { 4 }
class Hidden
  public :tap, :then, :yield_self
end
p h.tap { 1 }.equal?(h), h.then { 5 }, h.yield_self { 6 }
begin
  h.tap
rescue LocalJumpError => e
  p e.message
end
class Failure < StandardError
  private :tap, :then
  def inside = [tap { }.equal?(self), self.then { message }]
end
p Failure.new("message").inside
