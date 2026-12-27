# a wrapper called again after the load path has changed, and one at the end of eighteen methods
def load_it(name) = require(name)
begin
  load_it("wrapper_part_j")
rescue LoadError => e
  puts e.message
end
$LOAD_PATH.unshift(File.join(__dir__, "wrapper_later"))
p load_it("wrapper_part_j"), WrapPartJ.hi
def step1(n) = step2(n)
def step2(n) = step3(n)
def step3(n) = step4(n)
def step4(n) = step5(n)
def step5(n) = step6(n)
def step6(n) = step7(n)
def step7(n) = step8(n)
def step8(n) = step9(n)
def step9(n) = step10(n)
def step10(n) = step11(n)
def step11(n) = step12(n)
def step12(n) = step13(n)
def step13(n) = step14(n)
def step14(n) = step15(n)
def step15(n) = step16(n)
def step16(n) = step17(n)
def step17(n) = step18(n)
def step18(n) = step19(n)
def step19(n) = require_relative(n)
p step1("wrapper_part_k"), WrapPartK.hi
