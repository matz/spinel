class User
  def __to_enum_each = :ok
end
class Bag
  def each
    yield 1
  end
end
p Bag.new.to_enum(:each).to_a
p User.instance_methods(false).include?(:__to_enum_each)
p User.new.public_methods(false).include?(:__to_enum_each)
