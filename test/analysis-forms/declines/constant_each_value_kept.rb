# `each` as the last statement of a begin block whose value is assigned: the
# object is kept under another name and written, so the constant stays a
# name and the program is refused.
RESERVED = [:safe]
alias_array = begin
  RESERVED.each { |x| }
end
alias_array << :blocked
class C
  def self.f(n)
    attr_accessor(n) unless RESERVED.include?(n)
  end
  f :safe
  f :blocked
  f :ok
end
p C.instance_methods(false).sort
