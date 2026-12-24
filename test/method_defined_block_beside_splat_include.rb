class H5
  [1].each { p [:block, method_defined?(:bar)] }
  def bar = 1
  include(*extra_modules) if respond_to?(:extra_modules)
end
