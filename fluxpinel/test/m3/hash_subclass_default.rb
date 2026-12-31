class Labels < Hash
  def default(key = nil)
    [:missing, key]
  end
end
class MoreLabels < Labels; end

def at(hash, key) = hash[key]
h = MoreLabels.new
h[:nil] = nil
h[:false] = false
p at(h, :nil), at(h, :false), at(h, :unknown), h.key?(:unknown)
p h.fetch(:unknown, :fallback)
class Labels
  def default(key = nil)
    self[key] = key.to_s
  end
end
p at(h, :new), h.key?(:new), at(h, :new)
class Labels
  remove_method :default
end
h.default = 12
p at(h, :other)
h.default_proc = proc { |_, k| [:proc, k] }
p at(h, :last)

class WithFallback < Hash
  private
  def default(key) = [key, super]
end
p WithFallback.new(3)[:one]

class NoDefault < Hash
  undef_method :default
end
begin
  p NoDefault.new[:absent]
rescue NoMethodError => e
  p e.class, e.name
end

def h.default(key) = [:own, key]
p h[:last], MoreLabels.new[:last]
