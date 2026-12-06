# A `{}` parameter default kept in an ivar that another write makes boxed
# (an initialize called again with a splat, the marshal_load idiom of Active
# Model's LazyAttributeHash; or a conditional write): a String key stored
# through the ivar widens the Hash where it is built
class Lazy
  def initialize(values, built = {})
    @values = values
    @built = built
  end

  def [](key)
    @built[key] ||= [key, @values[key]]
  end

  def marshal_load(values)
    initialize(*values)
  end
end

lazy = Lazy.new({ "foo" => "1" })
p lazy["foo"]
lazy.marshal_load([{ "bar" => "2" }])
p lazy["bar"]

class Pick
  def initialize(x, b = {})
    @b = x == 1 ? b : x
  end

  def put(k) = @b[k] = 1
  def show = @b
end

o = Pick.new(1)
o.put(:s)
o.put("s")
p o.show
