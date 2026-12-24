# A private def in a block that may not run: an object's private_methods(false)
# lists it once the block has run, as its class's private_instance_methods(false)
# does
class C
  (ENV["SPINEL_TEST_UNSET_VARIABLE"] ? [] : [1]).each { private def pv = 1 }
  (ENV["SPINEL_TEST_UNSET_VARIABLE"] ? [1] : []).each { private def pq = 1 }
  [1].each { private def pw = 1 }
end
p C.new.private_methods(false).sort, C.private_instance_methods(false).sort
