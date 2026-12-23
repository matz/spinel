module M; W = 1; end
X = 5
p M.const_defined?(["X"].join)
p Object.const_defined?(["Struct"].join)
p Object.const_defined?(["StandardError"].join)
p M.const_defined?(["Thread"].join)
class K3; end
module Inc; Z = 3; end
class K3; include Inc; end
p K3.const_defined?(["Z"].join)
