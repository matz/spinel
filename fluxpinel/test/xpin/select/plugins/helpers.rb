# The interpreter runs this file; bin/helpers.rb loads it.
Base.helpers do
  def shout(s) = s.upcase + "!"
end
p [Base.method_defined?(:shout), Base.singleton_methods.include?(:shout)]
Base.get("/") { shout(title) }
puts Base.call("/")

# the subclass gets the method, and its own class_eval stays its own
Page.helpers do
  def page = "page of #{title}"
end
p [Page.method_defined?(:page), Base.method_defined?(:page), Page.new.shout("x")]

# class_exec passes its arguments, and self is the class
Base.helpers_exec(3) do |n|
  define_method(:triple) { |x| x * n }
  def named = self.class.name
end
p [Base.new.triple(4), Page.new.named]

# module_eval of a compiled module
Tools.helpers do
  def tool = :tool
end
class Sheet
  include Tools
end
p [Tools.method_defined?(:tool), Sheet.new.tool]

# instance_exec with a class as its receiver keeps its own meaning, also
# after a class_eval
Base.on(Base) { def of_class = :of_class }
p [Base.method_defined?(:of_class), Base.of_class]
Base.helpers { def last = :last }
Base.on(Page) { def of_page = :of_page }
p [Base.method_defined?(:last), Page.method_defined?(:of_page), Page.of_page]

# an object as the receiver
o = Base.new
Base.on(o) { def only_o = title + "!" }
p [o.only_o, Base.method_defined?(:only_o)]

# the receiver of the compiled class_eval is a variable
Page.through { def by_var = :by_var }
p [Page.method_defined?(:by_var), Page.singleton_methods.include?(:by_var)]
Base.either(Page) { def as_class = :as_class }
one = Page.new
Base.either(one) { def as_object = :as_object }
p [Page.method_defined?(:as_class), Page.method_defined?(:as_object), one.as_object]

# a Proc value in place of a literal block, and a method of the file
adder = proc { def added = :added }
Base.helpers(&adder)
def more = Base.helpers { def from_method = :from_method }
more
p [Base.new.added, Base.new.from_method]
