# A rescue modifier whose try is a conditional answering nil -- a loop or a
# nil in an arm, a missing else -- answers that nil beside the rescue arm's
# value, as a bare loop or nil does, whatever slot the rescue arm makes:
# Boolean, Integer, Float, String, Symbol, Array, Range. A conditional whose
# arms all raise answers the rescue arm.

flag = ARGV.empty?
nflag = !flag
def wl = (while false; end)

v = (while false; end if flag) rescue true
p v
v = (until true; end if !flag) rescue 5
p v
v = (while false; end if flag) rescue 7
p v
v = (while false; end if flag) rescue 2.5
p v
v = (while false; end if flag) rescue "s"
p v
v = (while false; end if flag) rescue :sym
p v
v = (while false; end if flag) rescue [1]
p v
v = (until true; end unless nflag) rescue 1..3
p v
v = (wl if flag) rescue false
p v
v = (flag ? (while false; end) : 3) rescue true
p v
v = (flag ? nil : (while false; end)) rescue 5
p v
v = (begin; 1; (while false; end); end if flag) rescue true
p v
v = (case 1 when 1 then (while false; end) end) rescue 4
p v

# a nil arm, a missing else, an ivar nothing sets
v = (nil if flag) rescue true
p v
v = (raise "x" if nflag) rescue true
p v
v = (@never if flag) rescue true
p v
v = (case flag when true then nil end) rescue true
p v
v = (unless flag then 3 end) rescue true
p v

# every arm raises: the rescue arm's value
v = (raise "x" if flag) rescue true
p v
v = (flag ? raise("y") : raise("z")) rescue 7
p v

def m1(f) = ((while false; end if f) rescue true)
p m1(true), m1(false)
def m2(f) = ((raise "q" if f) rescue 1.5)
p m2(true), m2(false)
