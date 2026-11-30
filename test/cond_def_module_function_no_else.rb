# Two ifs with no else under module_function: maybe no arm runs, and the
# NoMethodError then names the module the call ran on, as CRuby's does.
module M
  module_function

  if ENV["SPINEL_TEST_NEVER_SET"]
    def m = 1
  end
  if ENV["SPINEL_TEST_NEVER_SET_EITHER"]
    def m = 2
  end
end
begin
  p M.m
rescue NoMethodError => e
  p e.message
end
