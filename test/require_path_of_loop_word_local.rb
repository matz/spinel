# `require` of a path that reads a local a literal loop makes of its word
# (`down = name.downcase.intern`): the files the words name are part of the
# program, and each loads when the require runs. A word whose file is
# missing raises LoadError there.
$LOAD_PATH.unshift File.join(__dir__, "require_path_of_loop_word_local")
module RplKit
  LOADERS = {}
  ["Minted", "Rouge"].each do |name|
    down = name.downcase.intern
    LOADERS[down] = lambda do
      require "rplkit/hl/#{down}"
      const_get(name)
    end
  end
  %w[Plain].each do |name|
    file = "#{name.downcase}_text"
    LOADERS[name] = -> { [require("rplkit/hl/#{file}"), require("rplkit/hl/#{file}")] }
  end
end

p RplKit.const_defined?(:Rouge), RplKit.const_defined?(:Plain)
p RplKit::LOADERS[:rouge].call.call("x")
p RplKit.const_defined?(:Rouge)
begin
  RplKit::LOADERS[:minted].call
rescue LoadError => e
  puts e.message
end
p RplKit::LOADERS["Plain"].call
p RplKit::Plain.call("y")
