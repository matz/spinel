# A proc a method writes to a variable as its last statement is that
# method's answer: its caller calls it with any argument, so the proc's
# parameters take what they are given.
def adapter(options)
  callback = options[:loader]
  $last = proc { |value| callback[value] }
end

def local_adapter(options)
  callback = options[:loader]
  made = (proc { |value| callback[value] })
end

def ivar_adapter(f)
  @made = ->(v) { f.(v) }
end

p adapter({ loader: ->(value) { value } }).call("s")
q = local_adapter({ loader: ->(value) { value } })
p q.call("t"), q.call(:u)
p ivar_adapter(->(v) { [v] }).call("w")
