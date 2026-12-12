# A load in a file that is not the main file.
module Deep
  def self.run(path)
    [load(path), File.exist?(__FILE__), File.basename(__dir__)]
  end
end
