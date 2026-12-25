module Ext; def self.included(b) = puts("top Ext #{b}"); end
module Outer
  module Ext; def hi = 1; end
  class A; include Ext; end
end
p Outer::A.new.hi
