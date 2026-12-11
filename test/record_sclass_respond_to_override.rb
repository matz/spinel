# Class-side respond_to? overrides (direct, qualified, aliased, inherited,
# extended, dynamic TY_CLASS, boxed, and branch conditions) and static
# constant-path define_singleton_method.

module ExtResp
  def respond_to?(m, include_all = false)
    m == :ext_only
  end
end

module RespHolder
  class A
    def self.respond_to?(m, include_all = false)
      m == :not_present
    end

    def self.self_check
      [respond_to?(:not_present), self.respond_to?(:not_present)]
    end
  end

  class B; end

  class E
    extend ExtResp
  end

  class Custom
    def self.respond_to?(m, include_all = false)
      m == :magic ? :custom_yes : false
    end
  end

  class D; end
  AliasA = A
end

class SubResp < RespHolder::A; end

RespHolder::D.define_singleton_method(:dsm_val) { 77 }

k1 = (ARGV.size == 999 ? RespHolder::B : RespHolder::A)
k2 = (ARGV.size == 999 ? RespHolder::A : RespHolder::B)
x = [RespHolder::A, 1][0]
y = [1, "a"][0]
xc = [RespHolder::Custom, 1][0]

p [
  RespHolder::A.respond_to?(:not_present),
  RespHolder::A.respond_to?(:other),
  RespHolder::AliasA.respond_to?(:not_present),
  SubResp.respond_to?(:not_present),
  RespHolder::E.respond_to?(:ext_only),
  RespHolder::B.respond_to?(:not_present),
  RespHolder::A.self_check,
  k1.respond_to?(:not_present),
  k2.respond_to?(:not_present),
  k2.respond_to?(:new),
  x.respond_to?(:not_present),
  y.respond_to?(:upcase),
  RespHolder::Custom.respond_to?(:magic),
  xc.respond_to?(:magic),
  (if RespHolder::A.respond_to?(:not_present); :yes; else :no; end),
  (RespHolder::A.respond_to?(:not_present) ? :t : :f),
  (if RespHolder::B.respond_to?(:not_present); :yes; else :no; end),
  RespHolder::D.respond_to?(:dsm_val),
  RespHolder::D.dsm_val,
]
