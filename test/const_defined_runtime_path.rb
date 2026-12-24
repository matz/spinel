module M; class Inner; Z = 3; end; end
p Object.const_defined?(["M::Inner"].join)
p Object.const_defined?(["M::Inner::Z"].join)
p M.const_defined?(["String"].join)
p M.const_defined?(["Inner::Z"].join)
p M::Inner.const_defined?(["String"].join)
