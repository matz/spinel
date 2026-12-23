class Object
  def try(name, *args) = public_send(name, *args)
end

class Base
  def update(other) = other
end

class Patcher
  def patch = Table.send(:remove_method, :regular_update)
end

p 5.try(:to_s)

class Table < Base
  alias_method :regular_update, :update unless method_defined?(:regular_update)

  def update(*others)
    others.map { |other| regular_update(other) }
  end
end

p Table.new.update({ b: 2 })
