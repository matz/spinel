#   spinel: 1 refusal, nothing written
class C
  class_eval { def zz; end } if ARGV.any?
  class_exec { attr_reader :rr } unless ARGV.empty?
end
p C.method_defined?(:zz), C.method_defined?(:rr), C.new.respond_to?(:zz)
