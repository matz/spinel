# warn(uplevel:) past 17 nested `for` bodies, beside a method of a warning
# method's name in a block, from a call a valued break wraps, and with
# messages whose arguments run in order.

class A
  def ping = warn("a", uplevel: 2)
end
class B
  def ping = 7
end
def run = yield
p(run { B.new.ping })
def outer = A.new.ping
outer

def report(&b) = (warn("brk", uplevel: 1); 9)
p(report { break 9 })

def mark(n) = ($stdout.puts("mark #{n}"); n.to_s)
warn(mark(1), [mark(2)], uplevel: 0)

for i1 in [1]
 for i2 in [1]
  for i3 in [1]
   for i4 in [1]
    for i5 in [1]
     for i6 in [1]
      for i7 in [1]
       for i8 in [1]
        for i9 in [1]
         for i10 in [1]
          for i11 in [1]
           for i12 in [1]
            for i13 in [1]
             for i14 in [1]
              for i15 in [1]
               for i16 in [1]
                for i17 in [1]
                 warn("nested", uplevel: 33)
                end
               end
              end
             end
            end
           end
          end
         end
        end
       end
      end
     end
    end
   end
  end
 end
end

# The parent never yields. The break still moves super into the prelude.
class Parent
  def value(&block)
    warn "parent", uplevel: 1
    7
  end
end

class Child < Parent
  def value
    n = super { break 42 }
    p n
  end
end

Child.new.value
