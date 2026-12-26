class RestWrite; def self.===(*r) = (r[0] << "s"; true); end
# the rest-first self.=== reached through a class in a local, a pin, a call
# that may give one of two classes, and an object of one of two classes
class RestNo; def self.===(x) = false; end
rk = RestWrite
rl = [2]
case rl
when rk then p rl
end
rp = [3]
case rp
in ^rk then p rp
end
def rest_pick(f) = f ? RestWrite : RestNo
rq = [4]
case rq
when rest_pick(ARGV.empty?) then p rq
end
class RestObj; def ===(*r) = (r[0] << "o"; true); end
class RestObjNo; def ===(x) = false; end
ro = [RestObj.new, RestObjNo.new].first
rs = [5]
case rs
when ro then p rs
end
