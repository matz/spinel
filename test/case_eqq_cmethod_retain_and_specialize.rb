# Implicit `K.===` from case/when and pattern matching retains Base.=== when
# a subclass specializes it, and specializes inherited `===` for subclasses
# with class-level instance variables.

class Base
  @tag = :hit
  def self.===(x)
    x == @tag
  end
  def self.noop
    :noop
  end
end

class Sub < Base
  @tag = :sub
end

p(case :hit
  when Base
    :when_base
  else
    :miss
  end)

p(case :hit
  in Base
    :in_base
  else
    :miss
  end)

p((:hit in Base))
:hit => Base
p :mr_base

p(case [:hit]
  in [Base]
    :in_arr
  else
    :miss
  end)

p(case { a: :hit }
  in { a: Base }
    :in_hash
  else
    :miss
  end)

p(case :hit
  in Integer | Base
    :in_alt
  else
    :miss
  end)

p(case :hit
  in Base if true
    :in_guard
  else
    :miss
  end)

p Sub.send([:noop].first)

# Implicit `Sub.===` alone specializes Sub's copy for Sub's own @tag.
class OnlyBase
  @tag = :base_only
  def self.===(x)
    x == @tag
  end
end

class OnlySub < OnlyBase
  @tag = :sub_only
end

p(case :sub_only
  when OnlySub
    :when_only_sub
  else
    :miss
  end)

p(case :sub_only
  in OnlySub
    :in_only_sub
  else
    :miss
  end)

p(case :base_only
  when OnlySub
    :wrong
  else
    :not_base
  end)

# Dynamic `when` and pinned pattern receivers specialize inherited `===`.
class DynBase
  @tag = :db
  def self.===(v)
    @tag == v
  end
end

class DynSub < DynBase
  @tag = :ds
end

k = [DynBase, DynSub][ARGV.empty? ? 1 : 0]
p(case :ds; when k; :matched_sub; else; :miss; end)
p(case :ds; in ^k; :in_pin_sub; else; :miss; end)
arr = [DynSub]
p(case :ds; when *arr; :splat_sub; else; :miss; end)
p(case :ds; when (ARGV.empty? ? DynSub : DynBase); :cond_sub; else; :miss; end)

# Standalone conditional `when` specializes inherited `===`.
class CondBase
  @tag = :cb
  def self.===(v)
    @tag == v
  end
end

class CondSub < CondBase
  @tag = :cs
end

p(case :cs; when (ARGV.empty? ? CondSub : CondBase); :cond_only_sub; else; :miss; end)
