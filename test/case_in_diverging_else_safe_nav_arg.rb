# A write inside the arguments of a safe-navigation call is skipped when the
# receiver is nil, so a read after it may see an unset local, even where the
# argument's case/in ends in an arm that never returns.
def via_raise(sink, v)
  sink&.push(case v
             in Integer then x = 7
             else raise "no"
             end)
  x
end

def via_abort(sink, v)
  sink&.push(case v
             in Integer then x = 8
             else abort "no"
             end)
  x
end

def via_exit(sink, v)
  sink&.concat([case v
                in Integer then x = 9
                else exit 3
                end])
  x
end

# the receiver of a safe navigation always runs, so its write is definite
def recv_write(v)
  (y = v)&.to_s
  y
end

# a plain call runs its arguments, so the write stays definite
def plain_call(sink, v)
  sink.push(case v
            in Integer then z = 10
            else raise "no"
            end)
  z
end

p via_raise(nil, 1), via_raise([], 2)
p via_abort(nil, 1), via_abort([], 2)
p via_exit(nil, 1), via_exit([], 2)
p recv_write(nil), recv_write(4)
p plain_call([], 5)
