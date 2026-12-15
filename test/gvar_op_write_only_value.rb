# A global written only by op-writes is nil until one runs
def wr = $w += 1
p((wr rescue $!.class))
p $w

def ws
  $s += "a"
end
p((ws rescue $!.class))

def wm = $m *= 2
p((wm rescue $!.message))

def twice
  [$t += 1, $t += 1]
end
p((twice rescue $!.class))
p $t.nil?
