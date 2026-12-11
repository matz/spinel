# A singleton def's receiver, `def $_.m`, is the $_ of the frame the def is
# in: here the enclosing method's (lastline_singleton_def_receiver_top: the
# global at the top level)
def outer_singleton
  $_ = Object.new
  def $_.k = 2
  $_.k
end
p outer_singleton
p $_
