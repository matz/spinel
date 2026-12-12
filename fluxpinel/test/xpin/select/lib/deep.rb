# A load in a file that is not the main file. `__FILE__` and `__dir__` are
# before and after the load on its line: the copy of this file that spinel
# reads has their values as text, so the bytes of the load are not those
# of this file.
module Deep
  def self.run(path)
    [File.basename(__FILE__), File.basename(__dir__), load(path), File.exist?(__FILE__), File.basename(__dir__)]
  end
end
