# Run from any Git checkout with Git credentials that can push to nuggslet/MGSM2Fix.
# Creates seven PR base branches. Does not change master, check out files, or force-push.
$ErrorActionPreference = "Stop"
$stackBases = @(
    @{ Branch = 'pr/05-thin-polygons'; Commit = 'a9b46e56042b5b0ad388b4bbee3019f7629f7276' }
    @{ Branch = 'pr/06-integral-english-grenade'; Commit = 'b0e6ad0eb7fe4082d8b32206dd722587d775eef4' }
    @{ Branch = 'pr/07-testing-aids'; Commit = '87c1230e6b9f1b30f57af09c1cd53cbd22659217' }
)
foreach ($stackBase in $stackBases) {
    git fetch https://github.com/TideGear/MGSM2Fix.git "refs/heads/$($stackBase.Branch)"
    if ($LASTEXITCODE -ne 0) { throw "Fetch failed for $($stackBase.Branch)" }
    $fetchedStackCommit = git rev-parse FETCH_HEAD
    if ($LASTEXITCODE -ne 0 -or $fetchedStackCommit -ne $stackBase.Commit) { throw "Branch changed since preparation; refresh this script before continuing." }
    git push git@github.com:nuggslet/MGSM2Fix.git --force "FETCH_HEAD:refs/heads/$($stackBase.Branch)"
    if ($LASTEXITCODE -ne 0) { throw "Push failed for $($stackBase.Branch)" }
}
Write-Host "Upstream base branches created. PRs 114-120 can now target the preceding branches."
