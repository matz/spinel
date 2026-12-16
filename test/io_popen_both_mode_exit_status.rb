# IO.popen with a mode of both ("r+") writes to the child, and the block's
# end reaps it and sets $?.
def write_to_child
  IO.popen(["sh", "-c", "cat; exit 4"], "r+") { |io| io.write("through popen\n") }
  p $?.to_i >> 8
end

write_to_child
