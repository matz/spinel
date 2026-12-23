require "tmpdir"

Dir.mktmpdir do |dir|
  six = "#{dir}/six"
  File.write(six, "abcdef")
  empty = "#{dir}/empty"
  File.write(empty, "")
  missing = "#{dir}/missing"
  p File.size?(six), File.zero?(six), File.empty?(six)
  p File.size?(empty), File.zero?(empty), File.empty?(empty)
  p File.size?(missing), File.zero?(missing), File.empty?(missing)
  File.open(six) { |f| p File.size?(f), File.zero?(f), File.empty?(f) }
  File.open(empty) { |f| p File.size?(f), File.zero?(f), File.empty?(f) }
  p File.size?("/@fluxpinel/host_missing_#{Process.pid}"), File.zero?("/@fluxpinel/host_missing_#{Process.pid}")
end
