# a constant of the program's own which is removed is not listed
module Process
  WNOHANG = 123
end
p Process.constants(false).include?(:WNOHANG)
Process.send(:remove_const, :WNOHANG)
p Process.constants(false).include?(:WNOHANG)
