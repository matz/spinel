# the constant `defined?` asks may be the module itself, by a write of any
# form: module_function over the chosen def stays refused (CRuby prints :rb)
module SU
  AL ||= self
  if defined?(AL.cmp)
    def cmp(a) = :nat
  else
    def cmp(a) = :rb
  end
  module_function :cmp
end
p SU.cmp(1)
