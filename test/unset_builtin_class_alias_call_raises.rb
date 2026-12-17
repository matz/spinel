# A call on a constant that names a builtin class where it is set, but whose
# assignment has not run, raises NameError before the call runs; once set
# the call runs on the class.
def try
  yield
rescue NameError => e
  p [e.class, e.message]
end
0.times { RF = Array }
try { p RF.new(2, 0) }
try { p RF.new(1) }
0.times { RS = String }
try { p RS.new("a") }
0.times { RH = Hash }
try { p RH.new }
try { p RH.name }
RG = Array if ARGV.size > 9
try { p RG.new(2) }
1.times { RA = Array }
try { p RA.new(2, 7) }
RK = Hash if ARGV.size < 9
try { p RK.new.size, RK.name }
