class Parent
  def value = yield
end
module M
  def value = :m
end
class Child < Parent; end
p Child.new.value { :blk }
class Child; include M; end
p Child.new.value
p Child.new.value { :blk2 }
