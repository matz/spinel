# Hash builtins called on self inside a rescue block in a reopened Hash
# reach the boxed Hash implementation.
class Hash
  def r_self_default
    begin
      self.default
    rescue NoMethodError
      :missing
    end
  end

  def r_bare_default
    begin
      default
    rescue NameError
      :missing
    end
  end

  def r_paren_default
    begin
      default()
    rescue NoMethodError
      :missing
    end
  end

  def r_self_default_proc
    begin
      self.default_proc
    rescue NoMethodError
      :missing
    end
  end

  def r_self_store
    begin
      self.store(:x, 9)
    rescue NoMethodError
      :missing
    end
  end

  def r_self_transform_keys
    begin
      self.transform_keys(&:to_s)
    rescue NoMethodError
      :missing
    end
  end

  def r_self_merge(other)
    begin
      self.merge!(other) { |_k, a, b| a + b }
    rescue NoMethodError
      :missing
    end
  end

  def r_self_merge_noblock(other)
    begin
      self.merge!(other)
    rescue NoMethodError
      :missing
    end
  end

  def r_self_missing
    begin
      self.no_such_hash_method
    rescue NoMethodError
      :missing
    end
  end
end

h = Hash.new(7)
p h.r_self_default
p h.r_bare_default
p h.r_paren_default
p Hash.new { |_, k| k }.r_self_default_proc.call({}, :ok)
h2 = { a: 1 }
p h2.r_self_store, h2
p({ a: 1 }.r_self_transform_keys)
p({ a: 1 }.r_self_merge({ a: 2, b: 3 }))
p({ a: 1 }.r_self_merge_noblock({ b: 4 }))
p h.r_self_missing
