require "fileutils"

p FileUtils.commands.size
p FileUtils.commands.include?("cp"), FileUtils.commands.include?("mkdir_p"), FileUtils.commands.include?("rm_rf")
p FileUtils.options.sort
p FileUtils.options_of(:cp)
p FileUtils.options_of("mkdir_p")
p FileUtils.options_of(:pwd)
p FileUtils.have_option?(:cp, :preserve)
p FileUtils.have_option?("cp", :noop)
p FileUtils.have_option?("cp", "preserve")
p FileUtils.have_option?(:cp, :bogus)
begin
  FileUtils.have_option?(:nope, :noop)
rescue ArgumentError => e
  p [e.class, e.message]
end
p FileUtils.collect_method(:preserve).sort
p FileUtils.collect_method(:secure).sort
p FileUtils.collect_method("preserve")
p FileUtils.collect_method(:bogus)
p FileUtils::OPT_TABLE["cp"]

class FileUtilsHost
  include FileUtils
end
p FileUtilsHost.new.respond_to?(:commands)
p FileUtils.respond_to?(:commands)
