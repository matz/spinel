class C
  if ARGV.any?
    class_eval { def zz; end }
  end
end
p C.method_defined?(:zz)
