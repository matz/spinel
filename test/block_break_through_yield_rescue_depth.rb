# A break in a block reached by a yield inside another spliced block leaves
# the call that received it, unwinding the rescue bodies and frames that
# call's site did not have open.

def inner
  yield
  :inner_end
end

def inner2
  inner { yield; break :i2 if $never }
  :inner2_end
end

# the yield sits in a rescue body, under a block that breaks itself
def in_rescue(f)
  begin
    raise "x"
  rescue
    inner { yield; break :ib if f }
  end
  :in_rescue_end
end

# ... and in a begin frame
def in_begin(f)
  begin
    inner { yield; break :ib if f }
  rescue => e
    p [:in_begin_rescue, e.message]
  end
  :in_begin_end
end

# three levels: the break crosses two spliced blocks
def deep
  begin
    raise "z"
  rescue
    inner2 { yield; break :d if $never }
  end
  :deep_end
end

p(in_rescue(false) { break :done })
p $!
p(in_rescue(true) { 1 })
p $!
p(in_begin(false) { break :done2 })
p [in_rescue(false) { break 1 }, in_begin(false) { break 2 }]
p(deep { break :deep_done })
p $!
v = in_rescue(false) { break }
p v
begin
  raise "y"
rescue => e
  p [:top, e.message, $!.message]
end
p $!
