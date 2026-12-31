# A method calls, with a block, a yielding method that only a subclass defines: as an operand, as a statement whose
# value is not used, and in a `case self` arm. Each was refused, or lost the call.
class Order
  def total
    if is_a?(GiftOrder)
      with_wrapping { |price| price * 2 } + 5
    else
      10
    end
  end
end

class GiftOrder < Order
  def with_wrapping = yield(10)
end

p GiftOrder.new.total
p Order.new.total
class Order2
  def ship
    with_wrapping { |price| puts "wrapped for #{price}" } if is_a?(GiftOrder2)
    puts "shipped"
  end
end

class GiftOrder2 < Order2
  def with_wrapping = yield(10)
end

GiftOrder2.new.ship
Order2.new.ship
class Order3
  def total
    case self
    when GiftOrder3 then with_wrapping { |price| price * 2 } + 5
    else 10
    end
  end
end

class GiftOrder3 < Order3
  def with_wrapping = yield(10)
end

p GiftOrder3.new.total
p Order3.new.total
