# A top-level def called in an instance_eval block runs on its receiver.
def usesiv = @z = (@z || 0) + 1
p usesiv
o = Object.new
p o.instance_eval { usesiv }
p o.instance_eval { @z }
