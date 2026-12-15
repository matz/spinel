class Parent
  def first(v) = v&.first
end
class Child < Parent
  def first(v) = super(v)
end
def run
  h = nil
  [7].each { |x| (h ||= []) << x }
  Child.new.first(h)
end
p run
def build
  value = nil
  [7].each { |v| (value ||= []) << v }
  value
end
def first(value) = value&.first
p first(build)
