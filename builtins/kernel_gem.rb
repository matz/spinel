# Kernel#gem in a compiled program, spliced by the parser for a program that
# calls it; the analysis renames the call (desugar_kernel_gem). A gem of
# CRuby's default or bundled gems is found by its gem name and activates once,
# as in Fluxpinel: true the first time, false after. No library says its
# version here, so a call with a requirement other than ">= 0" is not taken. Any
# other name is a Gem::MissingSpecError, a LoadError.
def __sp_gem_names
  %w[
    abbrev base64 benchmark bigdecimal bundler csv date debug delegate did_you_mean digest drb english erb
    error_highlight etc fcntl fiddle fileutils find forwardable getoptlong io-console io-nonblock io-wait ipaddr
    irb json logger matrix minitest mutex_m net-ftp net-http net-imap net-pop net-protocol net-smtp nkf observer
    open-uri open3 openssl optparse ostruct power_assert pp prettyprint prime prism pstore psych racc rake rbs
    rdoc readline reline repl_type_completor resolv resolv-replace rexml rinda rss ruby2_keywords
    rubygems-update securerandom shellwords singleton stringio strscan syntax_suggest syslog tempfile test-unit
    time timeout tmpdir tsort typeprof un uri weakref yaml zlib
  ]
end

def __sp_kernel_gem(name, *requirements)
  raise ArgumentError, "dependency name must be a String, was #{name.inspect}" unless name.is_a?(String)
  raise Gem::MissingSpecError.new("Could not find '#{name}' (>= 0)", name: name) unless __sp_gem_names.include?(name)
  # CRuby has activated these before the program
  $__sp_gems ||= ["error_highlight", "did_you_mean", "syntax_suggest"]
  return false if $__sp_gems.include?(name)
  $__sp_gems += [name.dup]   # (a new Array: another thread may be reading the old one)
  true
end

# A require of a gem's feature activates the gem: the feature with its slashes
# as hyphens (io/console is io-console), or its first segment (json/add/core
# is json). The analysis puts a call ahead of each such require, a require
# whose value is read included.
def __sp_gem_of_feature(feature)
  feature = feature.delete_suffix(".rb")
  name = feature.tr("/", "-")
  name = feature.split("/").first.to_s unless __sp_gem_names.include?(name)
  __sp_kernel_gem(name) if __sp_gem_names.include?(name)
end
