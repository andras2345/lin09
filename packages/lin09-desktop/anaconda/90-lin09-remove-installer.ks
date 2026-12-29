%post
# The installed system does not need the installer. Removing it also removes
# more than a hundred packages that only the installer uses, so there is less
# to update. Nothing is downloaded, and the installation is complete without it.
dnf --assumeyes --disablerepo='*' remove lin09-live lin09-setup livesys-scripts 'anaconda*'
# notes of the program that built the image
rm -f /.profile /.kconfig
%end
