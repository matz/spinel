# spinel: reject-unsupported: a def under a condition only the run time decides
class Object
  def try(name, *args) = public_send(name, *args)
end

class Patcher
  def patch = Table.class_eval { def regular_update(other) = :patched }
end

class Table < Hash
  Patcher.new.try(:patch)
  alias_method :regular_update, :update unless method_defined?(:regular_update)

  def update(*others)
    others.map { |other| regular_update(other) }
  end
end

t = Table.new
p t.update({ b: 2 })
