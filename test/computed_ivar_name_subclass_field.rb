# A computed-name instance_variable_set / _get / _defined? in a method the
# superclass defines reaches the fields only a subclass declares: the
# subclass instance's own @name, not the superclass's object table.

class Base
  def initialize(assigns)
    @own = 0
    assigns.each { |key, value| instance_variable_set("@#{key}", value) }
  end

  def get(key) = instance_variable_get("@#{key}")
  def has?(key) = instance_variable_defined?("@#{key}")
  def own = @own
end

class View < Base
  def show = "#{@name.capitalize} x#{@count + 1}"
end

class Other < Base
  def label = @label
end

v = View.new({ name: "alice", count: 2, own: 5, extra: :e })
puts v.show
p v.own
p v.get(:name)
p v.get(:extra)
p v.has?(:count)
p v.has?(:nothing)

o = Other.new({ label: "lbl" })
p o.label
p o.get(:label)
p o.has?(:name)

b = Base.new({ own: 7, other: 1 })
p b.own
p b.get(:other)

# a typed receiver whose class has subclasses
def set_on(obj) = obj.instance_variable_set(:"@#{"name"}", "carol")
w = View.new({ name: "bob", count: 0 })
set_on(w)
puts w.show
