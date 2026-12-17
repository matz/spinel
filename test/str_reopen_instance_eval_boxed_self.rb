# self in an instance_eval block inside a String reopening's method is the
# block's receiver (a boxed value too), not the reopening's String handle.
class String
  def other_class(o) = { k: o, j: "s" }[:k].instance_eval { self.class }
  def other_self(o) = { k: o, j: "s" }[:k].instance_eval { self }
  def own_class = instance_eval { self.class }
  def own_up = instance_eval { upcase }
  def str_of(o) = [o, 1][0].instance_eval { self + "!" }
end
p "x".other_class(1), "x".other_class("y"), "x".other_class(:z)
p "x".other_self(2.5), "x".other_self("w")
p "x".own_class, "ab".own_up
p "x".str_of("q")
class Array
  def first_class = [self, 1][0].instance_eval { self.class }
end
p [1].first_class
