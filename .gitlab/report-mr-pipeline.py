#!/usr/bin/env python3

# report-mr-pipeline.py - utility for GIMP CI.
# Copyright (C) 2026 Jehan
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as
# published by the Free Software Foundation, either version 3 of the
# License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

import gitlab
import http
import os
import re
import sys

artifacts = { }

def add_artifact(label, url):
  global artifacts
  host = 'gitlab.gnome.org'
  if not url.startswith(f'https://{host}'):
    print(f"[ERROR] Unexpected URL: {url}")
    sys.exit(1)
  path = url[len(f'https://{host}'):]
  connection = http.client.HTTPSConnection(host)
  # We don't download, only check for existence.
  connection.request("HEAD", path,
                     headers={'User-Agent': 'Mozilla/5.0', "Host": host})
  response = connection.getresponse()
  artifacts[label] = { 'url': url }
  if response.status != 200:
    artifacts[label]['reason'] = response.reason
  connection.close()

def main():
  global artifacts
  token       = os.getenv('WILBOT_GUEST')
  api_url     = os.getenv("CI_SERVER_URL")
  project_id  = os.getenv("CI_PROJECT_ID")
  mr_iid      = os.getenv("CI_MERGE_REQUEST_IID")
  pipeline_id = os.getenv('CI_PIPELINE_ID')
  version_pat = re.compile(r"version *: *'([^']*)'")

  gimp_version = None
  with open('meson.build', 'r') as f:
    for line in f:
      match = version_pat.search(line)
      if match is not None:
        # We assume the project() is always at the top.
        gimp_version = match.group(1)
        break
    else:
      print("[ERROR] GIMP version not found in root meson.build.")
      sys.exit(1)

  gl = gitlab.Gitlab(api_url, private_token=token, retry_transient_errors=True)
  try:
    gl.auth()
  except gitlab.GitlabAuthenticationError as exc:
    print(f"[ERROR] GitLab authentication failed: {exc}")
    print(f"        api_url: {api_url}")
    if token is None or len(token) == 0:
      # Do not leak the token in the CI, but warn if it's missing.
      print(f"        token missing.")
    sys.exit(1)

  project  = gl.projects.get(project_id)
  mr       = project.mergerequests.get(mr_iid)
  pipeline = project.pipelines.get(pipeline_id)

  base_path = 'artifacts/raw/'
  expected_release_jobs = [ 'sources-debian', 'dev-docs',
                            'dist-appimage-weekly', 'dist-snap-weekly',
                            'dist-mac-weekly',
                            'dist-installer-weekly', 'dist-store-weekly' ]
  for job in pipeline.jobs.list(iterator=True):
    if job.name in expected_release_jobs:
      expected_release_jobs.remove(job.name)
    if job.stage != 'distribution' or job.status != 'success':
      continue
    if job.name == 'dist-appimage-weekly':
      url = os.path.join(job.web_url, base_path,
                         f'build/linux/appimage/_Output/GIMP-{gimp_version}-x86_64.AppImage')
      add_artifact('AppImages (x86_64)', url)
      url = os.path.join(job.web_url, base_path,
                         f'build/linux/appimage/_Output/GIMP-{gimp_version}-aarch64.AppImage')
      add_artifact('AppImages (Aarch64)', url)
    elif job.name == 'dist-flatpak-weekly':
      url = os.path.join(job.web_url, base_path,
                         'build/linux/flatpak/_Output/org.gimp.GIMP.Nightly-x86_64.flatpak')
      add_artifact('Flatpak (x86_64)', url)
      url = os.path.join(job.web_url, base_path,
                         'build/linux/flatpak/_Output/org.gimp.GIMP.Nightly-aarch64.flatpak')
      add_artifact('Flatpak (Aarch64)', url)
    elif job.name == 'dist-snap-weekly':
      url = os.path.join(job.web_url, base_path,
                         'build/linux/snap/_Output/gimp-experimental_amd64.snap')
      add_artifact('Snap (x86_64)', url)
      url = os.path.join(job.web_url, base_path,
                         'build/linux/snap/_Output/gimp-experimental_arm64.snap')
      add_artifact('Snap (Aarch64)', url)
    elif job.name == 'dist-installer-weekly':
      url = os.path.join(job.web_url, base_path,
                         f'build/windows/installer/_Output/gimp-{gimp_version}-setup.exe')
      add_artifact('Windows universal installer', url)
    elif job.name == 'dist-store-weekly':
      url = os.path.join(job.web_url, base_path,
                         f'build/windows/store/_Output/GIMP.GIMPInsider_{gimp_version}0.0_neutral.msixbundle')
      add_artifact('Windows MSIX', url)
      url = os.path.join(job.web_url, base_path, f'build/windows/store/_Output/pseudo-gimp.pfx')
      artifacts['Windows MSIX']['more'] = f'Install per [instructions](https://www.gimp.org/downloads/devel/#win-nightly) with the [PFX Certificate]({url}).'
    elif job.name == 'dist-mac-weekly':
      url = os.path.join(job.web_url, base_path,
                         f'build/macos/dmg/_Output/gimp-{gimp_version}-arm64.dmg')
      add_artifact('macOS DMG (Aarch64/Silicon)', url)
      url = os.path.join(job.web_url, base_path,
                         f'build/macos/dmg/_Output/gimp-{gimp_version}-x86_64.dmg')
      add_artifact('macOS DMG (x86_64/Intel)', url)

  comment = ''
  issue_comment = ''
  missing_artifact = False
  for artifact in artifacts:
    comment += f'\n* [{artifact}]({artifacts[artifact]['url']})'
    if 'reason' in artifacts[artifact]:
      comment += f" (**error: {artifacts[artifact]['reason']}**)"
      missing_artifact = True
    else:
      # Alternative comment for release issue, with only found artifacts.
      issue_comment += f'\n* [{artifact}]({artifacts[artifact]['url']})'
      if 'more' in artifacts[artifact]:
        comment += f'<br/>\n  {artifacts[artifact]['more']}'
        issue_comment += f'<br/>\n  {artifacts[artifact]['more']}'

  is_release_mr = 'Release' in mr.labels

  if comment != '' or is_release_mr:
    comment = f'[Pipeline #{pipeline.id}]({pipeline.web_url}) created the following test binaries:\n{comment}\n\n'
    comment += '''
⚠  We remind that these are unstable builds and even for packages
which usually come with auto-updates (such as Windows MSIX, Linux
Flatpak or Linux Snap), it isn't the case here. Therefore after thorough testing
and commenting, we highly recommend not to forget to uninstall the
test package. ⚠
'''
    if is_release_mr and len(expected_release_jobs) > 0:
      comment += f'''
-------------------------
The following distribution jobs are missing from this ~Release MR:
* {"\n* ".join(expected_release_jobs)}
'''
    mr.notes.create({"body": comment.strip()})
    if is_release_mr and issue_comment != '':
      issue_comment = f'Dear testers, here are the latest test binaries:\n{issue_comment}\n\n'
      # For release MRs, we also comment to the corresponding issue,
      # with the following differences:
      # * While the MR comment shows all artifacts (with failure
      #   reasons), the issue comment shows only existing artifacts.
      # * We only mention missing jobs on the MR comment.
      issue_pattern = re.compile(r"#(\d+)\b")
      match = issue_pattern.search(mr.title)
      if match is None:
        print(f"[ERROR] The associated release issue is missing from the MR title.")
        sys.exit(1)
      issue_iid = int(match.group(1))
      try:
        issue = project.issues.get(issue_iid)
      except gitlab.exceptions.GitlabGetError as error:
        print(f"[ERROR] Associated issue #{issue_iid} not found: {error}")
        sys.exit(1)
      issue.notes.create({'body': issue_comment.strip()})

  if missing_artifact or (is_release_mr and len(expected_release_jobs) > 0):
    sys.exit(1)
  else:
    sys.exit(0)

if __name__ == "__main__":
  main()
