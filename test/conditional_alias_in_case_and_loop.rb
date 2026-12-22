# An alias in a case arm, a loop body or a `||=` value is defined when that
# code runs, and not when it does not.

def a = "a"
def try(name)
  send(name)
rescue NoMethodError, NameError => e
  e.class.name
end

n = [1, 2].size
case n
in 2
  alias in_taken a
in 3
  alias in_skipped a
end
case n
when 2
  alias when_taken a
when 3
  alias when_skipped a
else
  alias else_skipped a
end
p try(:in_taken), try(:in_skipped), try(:when_taken), try(:when_skipped), try(:else_skipped)

i = 0
while i < 1
  alias while_taken a
  i += 1
end
while i > 5
  alias while_skipped a
end
until i > 1
  alias until_taken a
  i += 1
end
for k in []
  alias for_skipped a
end
for k in [1]
  alias for_taken a
end
p try(:while_taken), try(:while_skipped), try(:until_taken), try(:for_taken), try(:for_skipped)

x = nil
x ||= begin
  alias or_taken a
  1
end
y = 2
y ||= begin
  alias or_skipped a
  3
end
p try(:or_taken), try(:or_skipped), respond_to?(:or_taken, true), respond_to?(:or_skipped, true)

class C
  def b = "b"
  j = 0
  while j < 1
    alias c_while b
    j += 1
  end
  case j
  in 1 then alias c_in b
  in 0 then alias c_in_skipped b
  end
end
p C.new.c_while, C.new.c_in, C.new.respond_to?(:c_in_skipped)
