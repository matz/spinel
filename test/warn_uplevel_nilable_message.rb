# warn(msg, uplevel: n) handles a nilable Integer or Float first message
# that evaluates to nil, writing the warning prefix and continuing.

def msg_int(flag)
  flag ? 42 : nil
end

def msg_flt(flag)
  flag ? 1.5 : nil
end

def warn_int(flag)
  warn(msg_int(flag), uplevel: 1)
end

def warn_int_u0(flag)
  warn(msg_int(flag), uplevel: 0)
end

def warn_int_two(flag)
  warn(msg_int(flag), "second", uplevel: 1)
end

def warn_flt(flag)
  warn(msg_flt(flag), uplevel: 1)
end

log = []
def side_int(log, flag)
  log << :ran
  flag ? 7 : nil
end

def warn_side(log, flag)
  warn(side_int(log, flag), uplevel: 1)
end

warn_int(false)
warn_int(true)
warn_int_u0(false)
warn_int_two(false)
warn_flt(false)
warn_flt(true)
warn_side(log, false)
p [:done, log]
