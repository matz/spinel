# The parentheses the compiler writes around a computed name beside a mixin hook are taken apart again; a
# program's own parentheses that spell the same names are its code, and all of it runs.
class Box
  def self.up = :up
end

def pick(receiver, flag)
  count = 0
  answer = receiver.public_send((__featn0 = :up; if flag then count += 1 end; __featn0))
  [answer, count]
end

p pick(Box, true)
p pick(Box, false)
