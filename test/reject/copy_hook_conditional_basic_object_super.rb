# Below BasicObject no Kernel method stands behind a copy hook a condition may leave out: a super that meets none is
# CRuby's NoMethodError. (CRuby prints true.)
class Blank < BasicObject
  def dup_from(o) = initialize_dup(o)
end
class Sub < Blank
  def initialize_dup(o)
    super
    :sub
  end
end
begin
  Sub.new.dup_from(Sub.new)
rescue NoMethodError
  p true
end
class Blank
  if ::ARGV.empty?
    def initialize_dup(o) = :blank
  end
end
