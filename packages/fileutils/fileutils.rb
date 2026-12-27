# Spinel bundled `fileutils` -- plain Ruby over Dir and File.
#
# Nothing here is carried C but the lookup of a user's or a group's name,
# which is etc's. Every method is a walk and a path calculation on
# primitives spinel already answers (Dir.mkdir / .rmdir / .entries / .exist?,
# File.directory? / .symlink? / .delete / .rename / .utime, IO.copy_stream),
# which is why this is a .rb and not a binding.
#
# What is absent is absent the way a subset is:
#
# * `verbose:` prints the equivalent shell command to $stdout before the
#   operation, spelled as CRuby spells it, and `noop:` prints (when verbose)
#   and does nothing else. Both are per call; there is no FileUtils::Verbose
#   / ::NoWrite / ::DryRun module to include.
# * no `secure:` on rm_r
#
# Every method takes a single path or a list of them, as CRuby's do, and
# returns what CRuby's return (mkdir_p and friends answer the list they were
# given; rm_rf answers it too).
module FileUtils
  # The user and group databases, for a name given to chown. Bound here from
  # etc's C, since requiring etc itself would drag all of Etc into every
  # program that requires this package. Not `native_lib "etc"`: under
  # --strict-require (spin build) that holds them back until the program
  # requires etc, and FileUtils.chown was refused.
  module Names
    native_lib "fileutils"
    native_obj "packages/etc/sp_etc.o"
    native_func :getpwnam, [:string], :nstring, "sp_etc_getpwnam"
    native_func :getgrnam, [:string], :nstring, "sp_etc_getgrnam"
  end
  private_constant :Names

  VERSION = "1.8.0"

  module_function

  # CRuby accepts a String, a Pathname, or an Array of either, nested or not.
  # `File.path` takes a Pathname without naming the class, which would drag the
  # pathname package into every program that requires this one, and raises
  # TypeError for anything that is not a path (nil, 1): `to_s` made those the
  # names "" and "1".
  def fu_list(arg)
    [arg].flatten.map { |x| File.path(x) }
  end

  # `verbose: true` reports the shell command CRuby's FileUtils reports,
  # before the operation runs (and instead of it under `noop:`). CRuby sends
  # it to $stdout (fileutils.rb's own fu_output_message defaults there), not
  # to $stderr, so a program that pipes its output sees these lines in it.
  def fu_output_message(msg)
    puts msg
    nil
  end

  def fu_mode_to_s(mode)
    mode.is_a?(Integer) ? sprintf("%o", mode) : mode.to_s
  end

  # A String mode is chmod(1)'s symbolic form, which reads the file's mode, so
  # each path gets its own number.
  def fu_mode(mode, path)
    mode.is_a?(String) ? fu_symbolic_mode(mode, path) : mode
  end

  def fu_symbolic_mode(mode, path)
    st = File.stat(path)
    current = st.mode & 0o7777
    mode.split(",").each do |clause|
      # "u+x-w" is ["u", "+", "x", "-", "w"], the who and then op, perm pairs
      parts = clause.split(/([=+-])/)
      raise ArgumentError, "invalid file mode: #{mode}" if parts.length < 2
      who = fu_who_mask(parts[0].empty? ? "a" : parts[0])
      (1...parts.length).step(2) do |i|
        op = parts[i]
        apply = op == "="
        bits = 0
        perm = i + 1 < parts.length ? parts[i + 1] : ""
        perm.each_char do |chr|
          case chr
          when "r" then bits |= 0o444
          when "w" then bits |= 0o222
          when "x" then bits |= 0o111
          when "X" then bits |= 0o111 if st.directory?
          when "s" then bits |= 0o6000
          when "t" then bits |= 0o1000
          when "u", "g", "o"
            # `g=u`: the bits another class has now, moved to this one's place
            current = fu_apply_mask(current, who, op, bits) if bits != 0
            apply = false
            from = fu_who_mask(chr)
            bits = (current & from) / (from & 0o111) * (who & 0o111)
          else
            raise ArgumentError, "invalid 'perm' symbol in file mode: #{chr}"
          end
        end
        current = fu_apply_mask(current, who, op, bits) if bits != 0 || apply
      end
    end
    current
  end

  def fu_who_mask(target)
    mask = 0
    target.each_char do |chr|
      case chr
      when "u" then mask |= 0o4700
      when "g" then mask |= 0o2070
      when "o" then mask |= 0o1007
      when "a" then mask |= 0o7777
      else raise ArgumentError, "invalid 'who' symbol in file mode: #{chr}"
      end
    end
    mask
  end

  def fu_apply_mask(mode, who, op, bits)
    case op
    when "=" then (mode & ~who) | (who & bits)
    when "+" then mode | (who & bits)
    else mode & ~(who & bits)
    end
  end

  # mkdir_p makes every missing component, and is NOT an error when the
  # directory is already there -- that is the whole difference from Dir.mkdir
  # and the reason nearly every caller wants this one.
  def mkdir_p(list, mode: nil, verbose: nil, noop: nil)
    fu_output_message("mkdir -p #{mode ? sprintf('-m %03o ', mode) : ''}#{fu_list(list).join(' ')}") if verbose
    return fu_list(list) if noop
    fu_list(list).each do |path|
      # Dir.mkdir raises ENOENT for the empty name, which has no component
      Dir.mkdir(path) if path.empty?
      # Walk down from the root building each missing component. Splitting on
      # "/" keeps a leading "/" as an empty first element, which is what makes
      # an absolute path rebuild as absolute.
      parts = path.split("/")
      acc = path.start_with?("/") ? "" : nil
      parts.each do |part|
        next if part.empty?
        acc = acc.nil? ? part : "#{acc}/#{part}"
        next if Dir.exist?(acc)
        # A racing process may have created it between the test and the call,
        # and a plain file sitting in the way is an error CRuby also raises.
        begin
          Dir.mkdir(acc)
          File.chmod(mode, acc) if mode
        rescue SystemCallError
          raise unless Dir.exist?(acc)
        end
      end
    end
    fu_list(list)
  end

  def makedirs(list, mode: nil, verbose: nil, noop: nil)
    mkdir_p(list, mode: mode, verbose: verbose, noop: noop)
  end

  def mkpath(list, mode: nil, verbose: nil, noop: nil)
    mkdir_p(list, mode: mode, verbose: verbose, noop: noop)
  end

  def mkdir(list, mode: nil, verbose: nil, noop: nil)
    fu_output_message("mkdir #{mode ? sprintf('-m %03o ', mode) : ''}#{fu_list(list).join(' ')}") if verbose
    return nil if noop
    fu_list(list).each do |path|
      Dir.mkdir(path)
      File.chmod(mode, path) if mode
    end
    fu_list(list)
  end

  def rmdir(list, parents: nil, verbose: nil, noop: nil)
    fu_output_message("rmdir #{parents ? '-p ' : ''}#{fu_list(list).join(' ')}") if verbose
    return nil if noop
    fu_list(list).each do |path|
      dir = path == "/" ? path : path.chomp("/")
      Dir.rmdir(dir)
      fu_rmdir_parents(dir) if parents
    end
    fu_list(list)
  end

  # `parents:` goes on up while the directories it leaves are empty.
  def fu_rmdir_parents(dir)
    parent = File.dirname(dir)
    until parent == "." || parent == dir
      dir = parent
      Dir.rmdir(dir)
      parent = File.dirname(dir)
    end
    nil
  rescue Errno::ENOTEMPTY, Errno::EEXIST, Errno::ENOENT
    nil
  end

  # rm removes files, never directories: a directory here is an error, as it
  # is in CRuby. rm_f swallows every error, which is what `force: true` means.
  def rm(list, force: nil, verbose: nil, noop: nil)
    fu_output_message("rm#{force ? ' -f' : ''} #{fu_list(list).join(' ')}") if verbose
    return nil if noop
    fu_list(list).each do |path|
      begin
        File.delete(path)
      rescue StandardError
        raise unless force
      end
    end
    fu_list(list)
  end

  def rm_f(list, verbose: nil, noop: nil)
    rm(list, force: true, verbose: verbose, noop: noop)
  end

  def safe_unlink(list, verbose: nil, noop: nil)
    rm(list, force: true, verbose: verbose, noop: noop)
  end

  def remove(list, force: nil, verbose: nil, noop: nil)
    rm(list, force: force, verbose: verbose, noop: noop)
  end

  def remove_file(path, force = false)
    rm([File.path(path)], force: force)
    nil
  end

  # rm_r walks a tree bottom-up. A SYMLINK to a directory is removed as a
  # link, not followed -- following it would delete a tree outside the one
  # named, which is the accident this check exists to prevent.
  def rm_r(list, force: nil, verbose: nil, noop: nil, secure: nil)
    fu_output_message("rm -r#{force ? 'f' : ''} #{fu_list(list).join(' ')}") if verbose
    return nil if noop
    fu_list(list).each { |path| fu_rm_tree(path, force ? true : false) }
    fu_list(list)
  end

  def rm_rf(list, verbose: nil, noop: nil, secure: nil)
    rm_r(list, force: true, verbose: verbose, noop: noop)
  end

  def rmtree(list, verbose: nil, noop: nil, secure: nil)
    rm_r(list, force: true, verbose: verbose, noop: noop)
  end

  def remove_entry(path, force = false)
    fu_rm_tree(File.path(path), force ? true : false)
    nil
  end

  def remove_dir(path, force = false)
    raise Errno::ENOTDIR, File.path(path) unless force || File.directory?(path)
    remove_entry(path, force)
  end

  def remove_entry_secure(path, force = false)
    fu_rm_tree(File.path(path), force ? true : false)
    nil
  end

  def fu_rm_tree(path, force)
    if File.symlink?(path) || !File.directory?(path)
      begin
        File.delete(path)
      rescue StandardError
        raise unless force
        return nil
      end
      return nil
    end
    entries = begin
      Dir.entries(path)
    rescue StandardError
      raise unless force
      return nil
    end
    entries.each do |e|
      next if e == "." || e == ".."
      fu_rm_tree("#{path}/#{e}", force)
    end
    begin
      Dir.rmdir(path)
    rescue StandardError
      raise unless force
    end
    nil
  end

  # cp copies file contents and, for a file it creates, the mode. A destination
  # that is an existing DIRECTORY takes the source's basename inside it, which
  # is what makes `cp(files, dir)` work.
  def cp(src, dest, preserve: nil, verbose: nil, noop: nil)
    fu_output_message("cp#{preserve ? ' -p' : ''} #{(fu_list(src) + [dest.to_s]).join(' ')}") if verbose
    return nil if noop
    fu_each_src_dest(src, dest) { |s, d| copy_file(s, d, preserve ? true : false) }
  end

  def copy(src, dest, preserve: nil, verbose: nil, noop: nil)
    cp(src, dest, preserve: preserve, verbose: verbose, noop: noop)
  end

  # A source that is itself a symbolic link is followed unless
  # `dereference_root: false`; a link inside the tree is copied as a link.
  def cp_r(src, dest, preserve: nil, verbose: nil, noop: nil, dereference_root: true, remove_destination: nil)
    if verbose
      flags = "#{preserve ? 'p' : ''}#{remove_destination ? ' --remove-destination' : ''}"
      fu_output_message("cp -r#{flags} #{(fu_list(src) + [dest.to_s]).join(' ')}")
    end
    return nil if noop
    fu_each_src_dest(src, dest) do |s, d|
      fu_copy_tree(dereference_root ? File.realpath(s) : s, d, preserve ? true : false, remove_destination ? true : false)
    end
  end

  # One entry, a whole tree when it is a directory, to exactly dest.
  def copy_entry(src, dest, preserve = false, dereference_root = false, remove_destination = false)
    s = dereference_root ? File.realpath(src) : File.path(src)
    fu_copy_tree(s, File.path(dest), preserve ? true : false, remove_destination ? true : false)
  end

  def copy_stream(src, dest)
    IO.copy_stream(src, dest)
  end

  # cp_r with hard links for the files: the directories are new, their files
  # are the source's.
  def cp_lr(src, dest, verbose: nil, noop: nil, dereference_root: true, remove_destination: false)
    if verbose
      flags = remove_destination ? " --remove-destination" : ""
      fu_output_message("cp -lr#{flags} #{(fu_list(src) + [dest.to_s]).join(' ')}")
    end
    return nil if noop
    fu_each_src_dest(src, dest) { |s, d| link_entry(s, d, dereference_root, remove_destination) }
  end

  def link_entry(src, dest, dereference_root = false, remove_destination = false)
    s = File.path(src)
    fu_link_tree(s, File.path(dest), dereference_root && File.directory?(s), remove_destination ? true : false)
    nil
  end

  # `follow` is for the root only: a link inside the tree is linked as itself.
  def fu_link_tree(src, dest, follow, remove_destination)
    st = follow ? File.stat(src) : File.lstat(src)
    File.unlink(dest) if remove_destination && File.file?(dest)
    unless st.directory?
      File.link(src, dest)
      return nil
    end
    if !File.exist?(dest) && File.expand_path(File.dirname(dest)) == File.expand_path(src)
      raise ArgumentError, "cannot link directory #{src} to itself #{dest}"
    end
    begin
      Dir.mkdir(dest)
    rescue SystemCallError
      raise unless File.directory?(dest)
    end
    Dir.children(src).each { |e| fu_link_tree("#{src}/#{e}", "#{dest}/#{e}", false, remove_destination) }
    nil
  end

  # copy_file copies one file's contents to dest, which takes the source's
  # mode when it is created; preserve also copies the times, the owner and the
  # mode. Symbolic links are always followed.
  def copy_file(src, dest, preserve = false, dereference = true)
    File.open(src.to_s, "rb") do |s|
      File.open(dest.to_s, "wb", s.stat.mode) { |f| IO.copy_stream(s, f) }
    end
    preserve ? fu_copy_metadata(File.stat(src.to_s), dest.to_s) : nil
  end

  # Yields each source with the path it goes to. A LIST always goes inside
  # dest, which must then be a directory (naming a file is the ENOENT or
  # ENOTDIR of "dest/name"); a single source goes inside only when dest is a
  # directory. `target_directory` false never looks inside dest, which one
  # source at most can then have. Answers the list, or the block's value for a
  # single source.
  def fu_each_src_dest0(src, dest, target_directory = true)
    if src.is_a?(Array)
      raise ArgumentError, "extra target #{fu_list(src)}" if !target_directory && src.size > 1
      src.each do |e|
        s = File.path(e)
        yield s, (target_directory ? File.join(File.path(dest), File.basename(s)) : File.path(dest))
      end
    else
      s = File.path(src)
      d = File.path(dest)
      d = File.join(d, File.basename(s)) if target_directory && File.directory?(d)
      yield s, d
    end
  end

  # The same, refusing a source that IS its destination: opening the copy for
  # writing would empty the one file both names stand for.
  def fu_each_src_dest(src, dest)
    fu_each_src_dest0(src, dest) do |s, d|
      raise ArgumentError, "same file: #{s} and #{d}" if File.identical?(s, d)
      yield s, d
    end
  end

  def fu_copy_metadata(st, dest)
    File.utime(st.atime, st.mtime, dest)
    mode = st.mode
    begin
      File.chown(st.uid, st.gid, dest)
    rescue Errno::EPERM, Errno::EACCES
      # someone else's file: the copy must not be setuid or setgid as us
      mode &= 0o1777
    end
    File.chmod(mode & 0o7777, dest)
  end

  def fu_copy_tree(src, dest, preserve, remove_destination)
    st = File.lstat(src)
    File.unlink(dest) if remove_destination && (File.file?(dest) || File.symlink?(dest))
    if st.symlink?
      File.symlink(File.readlink(src), dest)
      return nil
    elsif st.directory?
      if !File.exist?(dest) && File.expand_path(File.dirname(dest)) == File.expand_path(src)
        raise ArgumentError, "cannot copy directory #{src} to itself #{dest}"
      end
      begin
        Dir.mkdir(dest)
      rescue SystemCallError
        raise unless File.directory?(dest)
      end
      Dir.children(src).each { |e| fu_copy_tree("#{src}/#{e}", "#{dest}/#{e}", preserve, remove_destination) }
    elsif st.file?
      copy_file(src, dest)
    else
      raise "cannot copy #{st.ftype}: #{src}"
    end
    preserve ? fu_copy_metadata(st, dest) : nil
  end

  # mv renames when it can. Across filesystems rename(2) answers EXDEV, and
  # there the move is a copy followed by a delete -- without the fallback,
  # moving out of /tmp onto another mount raised where CRuby succeeds. Any
  # other failure is the caller's, and leaves the source alone.
  def mv(src, dest, force: nil, verbose: nil, noop: nil, secure: nil)
    fu_output_message("mv#{force ? ' -f' : ''} #{(fu_list(src) + [dest.to_s]).join(' ')}") if verbose
    return nil if noop
    fu_each_src_dest(src, dest) do |s, d|
      begin
        raise Errno::EEXIST, d if File.directory?(d)
        begin
          File.rename(s, d)
        rescue Errno::EXDEV, Errno::EPERM
          fu_copy_tree(s, d, true, false)
          fu_rm_tree(s, force ? true : false)
        end
      rescue SystemCallError
        raise unless force
      end
    end
  end

  def move(src, dest, force: nil, verbose: nil, noop: nil, secure: nil)
    mv(src, dest, force: force, verbose: verbose, noop: noop)
  end

  # install copies each source unless the destination already holds the same
  # contents, making the destination's directory first, then gives the copy
  # mode (read against the source, for a symbolic one) and, with preserve, the source's
  # times. A list of sources, or a destination that is a directory, takes
  # each source's basename inside it. owner: and group: are chown's.
  def install(src, dest, mode: nil, owner: nil, group: nil, preserve: nil, noop: nil, verbose: nil)
    if verbose
      flags = "#{preserve ? ' -p' : ''}#{mode ? " -m #{fu_mode_to_s(mode)}" : ''}" \
              "#{owner ? " -o #{owner}" : ''}#{group ? " -g #{group}" : ''}"
      fu_output_message("install -c#{flags} #{(fu_list(src) + [dest.to_s]).join(' ')}")
    end
    return nil if noop
    uid = fu_get_uid(owner)
    gid = fu_get_gid(group)
    fu_each_src_dest(src, dest) do |s, d|
      st = File.stat(s)
      next if File.exist?(d) && compare_file(s, d)
      remove_file(d, true)
      # a destination spelled with a trailing slash is a directory to make
      if d.end_with?("/")
        mkdir_p(d)
        copy_file(s, d + File.basename(s))
      else
        mkdir_p(File.expand_path("..", d))
        copy_file(s, d)
      end
      File.utime(st.atime, st.mtime, d) if preserve
      File.chmod(fu_mode(mode, s), d) if mode
      File.chown(uid, gid, d) if uid || gid
      nil
    end
  end

  # touch updates the times and creates what is missing, which then takes
  # mtime: too. `nocreate:` leaves a missing file the ENOENT it is, as CRuby's
  # does (touch(1) -c is silent).
  def touch(list, mtime: nil, nocreate: nil, verbose: nil, noop: nil)
    t = mtime || Time.now
    if verbose
      fu_output_message("touch #{nocreate ? '-c ' : ''}#{mtime ? mtime.strftime('-t %Y%m%d%H%M.%S ') : ''}#{fu_list(list).join(' ')}")
    end
    return nil if noop
    fu_list(list).each do |path|
      begin
        File.utime(t, t, path)
      rescue Errno::ENOENT
        raise if nocreate
        File.open(path, "a") { |f| }
        File.utime(t, t, path) if mtime
      end
    end
    fu_list(list)
  end

  def ln_s(src, dest, force: nil, relative: false, target_directory: true, verbose: nil, noop: nil)
    if relative
      return ln_sr(src, dest, target_directory: target_directory, force: force, verbose: verbose, noop: noop)
    end
    flags = "#{force ? 'f' : ''}#{target_directory ? '' : 'T'}"
    fu_output_message("ln -s#{flags} #{(fu_list(src) + [dest.to_s]).join(' ')}") if verbose
    return nil if noop
    fu_each_src_dest0(src, dest, target_directory ? true : false) do |s, d|
      remove_file(d, true) if force
      File.symlink(s, d)
    end
  end

  def symlink(src, dest, force: nil, relative: false, target_directory: true, verbose: nil, noop: nil)
    ln_s(src, dest, force: force, relative: relative, target_directory: target_directory, verbose: verbose, noop: noop)
  end

  def ln_sf(src, dest, verbose: nil, noop: nil)
    ln_s(src, dest, force: true, verbose: verbose, noop: noop)
  end

  # A link that names its target relative to the directory the link is in,
  # through the names as given or, when that is shorter, the real ones.
  def ln_sr(src, dest, target_directory: true, force: nil, verbose: nil, noop: nil)
    flags = "#{force ? 'f' : ''}#{target_directory ? '' : 'T'}"
    fu_each_src_dest0(src, dest, target_directory ? true : false) do |s, d|
      dir = File.dirname(d)
      link = fu_relative_names(fu_split_path(s), fu_split_path(dir))
      real = begin
        fu_relative_names(fu_split_path(File.realdirpath(s)), fu_split_path(File.realpath(dir)))
      rescue SystemCallError
        link
      end
      link = real if link.size > real.size
      target = File.join(link)
      fu_output_message("ln -s#{flags} #{target} #{d}") if verbose
      next if noop
      remove_file(d, true) if force
      File.symlink(target, d)
    end
  end

  # The names of a path, a leading "." or "/" first; ".." takes back the name
  # before it unless that is a symbolic link.
  def fu_split_path(path)
    list = [path.start_with?("/") ? "/" : "."]
    path.split("/").each do |name|
      next if name.empty? || name == "."
      if name == ".." && list.size > 1 && list.last != ".." && !File.symlink?(File.join(list))
        list.pop
      else
        list << name
      end
    end
    list
  end

  def fu_relative_names(target, base)
    i = 0
    i += 1 while i < target.size && i < base.size && target[i] == base[i]
    names = [".."] * (base.size - i) + target[i..]
    names.shift while names.size > 1 && names.first == "."
    names
  end

  def ln(src, dest, force: nil, verbose: nil, noop: nil)
    fu_output_message("ln#{force ? ' -f' : ''} #{(fu_list(src) + [dest.to_s]).join(' ')}") if verbose
    return nil if noop
    fu_each_src_dest0(src, dest) do |s, d|
      remove_file(d, true) if force
      File.link(s, d)
    end
  end

  def link(src, dest, force: nil, verbose: nil, noop: nil)
    ln(src, dest, force: force, verbose: verbose, noop: noop)
  end

  def chmod(mode, list, verbose: nil, noop: nil)
    fu_output_message("chmod #{fu_mode_to_s(mode)} #{fu_list(list).join(' ')}") if verbose
    return nil if noop
    fu_list(list).each { |path| File.chmod(fu_mode(mode, path), path) }
    fu_list(list)
  end

  def chmod_R(mode, list, verbose: nil, noop: nil, force: nil)
    fu_output_message("chmod -R#{force ? 'f' : ''} #{fu_mode_to_s(mode)} #{fu_list(list).join(' ')}") if verbose
    return nil if noop
    fu_list(list).each { |path| fu_chmod_tree(mode, path, force ? true : false) }
    fu_list(list)
  end

  def fu_chmod_tree(mode, path, force)
    begin
      # a link has no mode of its own, and chmod(2) would change its target
      File.chmod(fu_mode(mode, path), path) unless File.symlink?(path)
    rescue StandardError
      raise unless force
    end
    return nil unless File.directory?(path) && !File.symlink?(path)
    Dir.entries(path).each do |e|
      next if e == "." || e == ".."
      fu_chmod_tree(mode, "#{path}/#{e}", force)
    end
    nil
  end

  # A user or a group is a name, an id, or an id in a String; nil leaves that
  # one as it is. A link is changed itself, not what it names.
  def chown(user, group, list, noop: nil, verbose: nil)
    fu_output_message("chown #{fu_owner_to_s(user, group)} #{fu_list(list).join(' ')}") if verbose
    return nil if noop
    uid = fu_get_uid(user)
    gid = fu_get_gid(group)
    fu_list(list).each { |path| fu_chown_path(uid, gid, path) }
    fu_list(list)
  end

  # force: goes on past an entry that cannot be changed.
  def chown_R(user, group, list, noop: nil, verbose: nil, force: nil)
    fu_output_message("chown -R#{force ? 'f' : ''} #{fu_owner_to_s(user, group)} #{fu_list(list).join(' ')}") if verbose
    return nil if noop
    uid = fu_get_uid(user)
    gid = fu_get_gid(group)
    fu_list(list).each { |path| fu_chown_tree(uid, gid, path, force) }
    fu_list(list)
  end

  def fu_owner_to_s(user, group)
    group ? "#{user}:#{group}" : (user || ":").to_s
  end

  def fu_chown_path(uid, gid, path)
    if File.symlink?(path)
      File.lchown(uid, gid, path)
    else
      File.chown(uid, gid, path)
    end
  end

  def fu_chown_tree(uid, gid, path, force)
    begin
      fu_chown_path(uid, gid, path)
    rescue StandardError
      raise unless force
    end
    return nil unless File.directory?(path) && !File.symlink?(path)
    Dir.children(path).each { |e| fu_chown_tree(uid, gid, "#{path}/#{e}", force) }
    nil
  end

  def fu_get_uid(user)
    return nil unless user
    return user if user.is_a?(Integer)
    return user.to_i if user.match?(/\A\d+\z/)
    entry = Names.getpwnam(user)
    raise ArgumentError, "can't find user for #{user}" unless entry
    entry.split("\x1f", -1)[2].to_i
  end

  def fu_get_gid(group)
    return nil unless group
    return group if group.is_a?(Integer)
    return group.to_i if group.match?(/\A\d+\z/)
    entry = Names.getgrnam(group)
    raise ArgumentError, "can't find group for #{group}" unless entry
    entry.split("\x1f", -1)[2].to_i
  end

  def cd(dir, verbose: nil, &block)
    fu_output_message("cd #{dir}") if verbose
    result = Dir.chdir(File.path(dir), &block)
    fu_output_message("cd -") if verbose && block
    result
  end

  def chdir(dir, verbose: nil, &block)
    cd(dir, verbose: verbose, &block)
  end

  def pwd
    Dir.pwd
  end

  def getwd
    Dir.pwd
  end

  # Compared by size first, then block by block. A file that is missing is the
  # caller's error (ENOENT), not a difference.
  def compare_file(a, b)
    return false unless File.size(a) == File.size(b)
    File.open(a, "rb") do |fa|
      File.open(b, "rb") { |fb| compare_stream(fa, fb) }
    end
  end

  def identical?(a, b)
    compare_file(a, b)
  end

  def cmp(a, b)
    compare_file(a, b)
  end

  def compare_stream(a, b)
    loop do
      sa = a.read(16384)
      sb = b.read(16384)
      return false if sa != sb
      return true if sa.nil?
    end
  end

  # Newer than every one of old_list that exists; the same time is not newer.
  def uptodate?(new, old_list)
    return false unless File.exist?(new)
    t = File.mtime(new)
    old_list.each do |o|
      next unless File.exist?(o)
      return false unless t > File.mtime(o)
    end
    true
  end

  OPT_TABLE = {
    "uptodate?" => [],
    "install" => [:mode, :owner, :group, :preserve, :noop, :verbose],
    "remove_file" => [],
    "ln" => [:force, :noop, :verbose],
    "link_entry" => [],
    "cp_lr" => [:noop, :verbose, :dereference_root, :remove_destination],
    "ln_sr" => [:target_directory, :force, :noop, :verbose],
    "makedirs" => [:mode, :noop, :verbose],
    "ln_s" => [:force, :relative, :target_directory, :noop, :verbose],
    "ln_sf" => [:noop, :verbose],
    "mkpath" => [:mode, :noop, :verbose],
    "safe_unlink" => [:noop, :verbose],
    "rmtree" => [:noop, :verbose, :secure],
    "cmp" => [],
    "identical?" => [],
    "chmod" => [:noop, :verbose],
    "chown" => [:noop, :verbose],
    "link" => [:force, :noop, :verbose],
    "symlink" => [:force, :relative, :target_directory, :noop, :verbose],
    "copy_file" => [],
    "cp" => [:preserve, :noop, :verbose],
    "copy" => [:preserve, :noop, :verbose],
    "cp_r" => [:preserve, :noop, :verbose, :dereference_root, :remove_destination],
    "copy_entry" => [],
    "remove_entry_secure" => [],
    "remove_entry" => [],
    "copy_stream" => [],
    "mv" => [:force, :noop, :verbose, :secure],
    "rm_r" => [:force, :noop, :verbose, :secure],
    "chdir" => [:verbose],
    "getwd" => [],
    "pwd" => [],
    "rm_f" => [:noop, :verbose],
    "mkdir" => [:mode, :noop, :verbose],
    "rmdir" => [:parents, :noop, :verbose],
    "rm" => [:force, :noop, :verbose],
    "remove" => [:force, :noop, :verbose],
    "rm_rf" => [:noop, :verbose, :secure],
    "remove_dir" => [],
    "compare_stream" => [],
    "compare_file" => [],
    "chmod_R" => [:noop, :verbose, :force],
    "chown_R" => [:noop, :verbose, :force],
    "move" => [:force, :noop, :verbose, :secure],
    "touch" => [:noop, :verbose, :mtime, :nocreate],
    "mkdir_p" => [:mode, :noop, :verbose],
    "cd" => [:verbose]
  }

  def self.commands
    OPT_TABLE.keys
  end

  def self.options
    out = []
    OPT_TABLE.each_value do |opts|
      opts.each do |o|
        s = o.to_s
        out << s unless out.include?(s)
      end
    end
    out
  end

  def self.have_option?(mid, opt)
    li = OPT_TABLE[mid.to_s]
    raise ArgumentError, "no such method: #{mid}" unless li
    li.include?(opt)
  end

  def self.options_of(mid)
    OPT_TABLE[mid.to_s].map { |o| o.to_s }
  end

  def self.collect_method(opt)
    out = []
    OPT_TABLE.each do |m, opts|
      out << m if opts.include?(opt)
    end
    out
  end
end
